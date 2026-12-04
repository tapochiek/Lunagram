param([Parameter(Mandatory)][string]$Bundle, [switch]$Workbench)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Windows.Forms
$bundlePath = (Resolve-Path -LiteralPath $Bundle).Path
$sample = Join-Path $bundlePath 'hello_world.plugin'
$profile = Join-Path $bundlePath 'LunagramData'
$log = Join-Path $env:LOCALAPPDATA 'Lunagram/plugins/logs/plugin-hello_world.log'
if ((Test-Path $profile) -or (Test-Path $log)) {
    throw 'The desktop smoke test requires a fresh profile and an unused example log.'
}
$project = New-Item -ItemType Directory -Path (Join-Path $bundlePath 'sample-project')
$destination = Join-Path $project.FullName 'hello_world.plugin'
$executable = if ($Workbench) { 'LunagramPluginWorkbench.exe' } else { 'Lunagram.exe' }
$client = Start-Process (Join-Path $bundlePath $executable) -WorkingDirectory $project.FullName -PassThru
$processCondition = [Windows.Automation.PropertyCondition]::new(
    [Windows.Automation.AutomationElement]::ProcessIdProperty, $client.Id)

function Wait-For($Description, [scriptblock]$Probe) {
    $deadline = [datetime]::UtcNow.AddSeconds(45)
    do {
        if ($client.HasExited) { throw "Client exited while waiting for $Description" }
        try {
            $found = & $Probe
            if ($found) { return $found }
        } catch [Windows.Automation.ElementNotAvailableException] {
            # Native and Qt dialogs replace accessibility elements as they open.
        }
        Start-Sleep -Milliseconds 250
    } until ([datetime]::UtcNow -ge $deadline)
    throw "Timed out waiting for $Description"
}

function Find-Control($Type, [scriptblock]$Matches) {
    $typeCondition = [Windows.Automation.PropertyCondition]::new(
        [Windows.Automation.AutomationElement]::ControlTypeProperty, $Type)
    $windows = [Windows.Automation.AutomationElement]::RootElement.FindAll(
        [Windows.Automation.TreeScope]::Children, $processCondition)
    foreach ($window in $windows) {
        foreach ($control in $window.FindAll([Windows.Automation.TreeScope]::Descendants, $typeCondition)) {
            if ($control.Current.IsEnabled -and (& $Matches $control.Current)) { return $control }
        }
    }
}

function Click-Button($Label, [scriptblock]$Matches) {
    $button = Wait-For $Label {
        Find-Control ([Windows.Automation.ControlType]::Button) $Matches
    }
    $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
}

try {
    if ($Workbench) {
        Click-Button 'plugin template action' { param($c) $c.Name -like 'New plugin*' }
    } else {
        Click-Button 'welcome screen' { param($c) $c.Name -eq 'Start Messaging' }
        Click-Button 'sign-in settings' { param($c) $c.Name -eq 'Settings' }
        Click-Button 'plugin template action' { param($c) $c.Name -eq 'Create example plugin' }
    }
    $edit = Wait-For 'native filename field' {
        Find-Control ([Windows.Automation.ControlType]::Edit) {
            param($c) $c.AutomationId -in @('1001', '1148') -or $c.Name -eq 'File name:'
        }
    }
    # A UIA ValuePattern edit need not notify the shell filename combo of a user edit.
    # Focus the real field and commit through the same keyboard route as a user.
    $edit.SetFocus()
    [Windows.Forms.Clipboard]::SetText($destination)
    [Windows.Forms.SendKeys]::SendWait('^a')
    [Windows.Forms.SendKeys]::SendWait('^v')
    Wait-For 'selected template pathname' {
        $edit.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value -eq $destination
    } | Out-Null
    [Windows.Forms.SendKeys]::SendWait('{ENTER}')
    Wait-For 'saved plugin' { Test-Path -LiteralPath $destination } | Out-Null
    if ((Get-FileHash $sample).Hash -ne (Get-FileHash $destination).Hash) {
        throw 'Client-created template differs from the bundled example'
    }
    if (Test-Path $log) { throw 'Plugin executed before approval' }
    $approve = if ($Workbench) { 'Yes' } else { 'Run this plugin' }
    Click-Button 'plugin approval' { param($c) $c.Name.Replace('&', '') -eq $approve }
    Wait-For 'load callback' { (Test-Path $log) -and (Select-String -LiteralPath $log -Quiet -SimpleMatch 'Hello from Lunagram') } | Out-Null
    $disable = if ($Workbench) { 'Disable' } else { 'Disable plugin' }
    Click-Button 'disable plugin' { param($c) $c.Name -eq $disable }
    Wait-For 'unload callback' { Select-String -LiteralPath $log -Quiet -SimpleMatch 'Goodbye from Lunagram' } | Out-Null
    if (!$Workbench -and !(Test-Path "$profile/tdata")) { throw 'The independent client profile was not created' }
    Write-Host 'Client created an editable plugin and ran both lifecycle callbacks with explicit approval.'
} finally {
    if (!$client.HasExited) {
        $null = $client.CloseMainWindow()
        if (!$client.WaitForExit(5000)) { $client.Kill() }
    }
}
