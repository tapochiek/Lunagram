#include "settings/sections/settings_plugins.h"

#include "core/application.h"
#include "core/file_utilities.h"
#include "lang/lang_file_parser.h"
#include "main/main_account.h"
#include "main/main_session.h"
#include "data/data_user.h"
#include "native/example_plugin.h"
#include "native/lifecycle.h"
#include "native/preview.h"
#include "settings/settings_common_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "styles/style_layers.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_settings.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtGui/QDesktopServices>
#include <QtCore/QJsonArray>
#include <QtCore/QLocale>
#include <QtCore/QStandardPaths>

namespace Settings {
namespace {

QString Localize(tr::phrase<> key, QString fallback) {
	if (QLocale(Lang::LanguageIdOrDefault(Lang::Id())).language() != QLocale::Russian) {
		return fallback;
	}
	static const auto values = [] {
		const auto file = u":/lunagram/lunagram_ru.strings"_q;
		auto result = Lang::FileParser::Result();
		Lang::FileParser(Lang::FileParser::ReadFile(file, file), [&](
				QLatin1String name, const QByteArray &value) {
			result.insert(Lang::GetKeyIndex(name), QString::fromUtf8(value));
		});
		return result;
	}();
	return values.value(key.base, fallback);
}

QString Text(tr::phrase<> key) {
	return Localize(key, key(tr::now));
}

rpl::producer<QString> Label(tr::phrase<> key) {
	return key() | rpl::map([=](QString value) { return Localize(key, std::move(value)); });
}

QString PythonPath() {
#ifdef Q_OS_WIN
	return QCoreApplication::applicationDirPath() + u"/lunagram-runtime/python.exe"_q;
#else
	return QCoreApplication::applicationDirPath() + u"/lunagram-runtime/bin/python3"_q;
#endif
}

QString LogDirectory() {
	const auto root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	return root.isEmpty() ? QString() : root + u"/Lunagram/plugins/logs"_q;
}

class PluginControls final : public Ui::VerticalLayout {
public:
	PluginControls(QWidget *parent, not_null<Window::Controller*> window);

private:
	void choose();
	void inspect(const QString &path);
	void review(const QJsonObject &manifest);

	not_null<Window::Controller*> _window;
	Ui::SettingsButton *_create = nullptr;
	Ui::SettingsButton *_choose = nullptr;
	Luna::Preview _preview;
	QString _path;
	rpl::variable<QString> _status;
};

PluginControls::PluginControls(QWidget *parent, not_null<Window::Controller*> window)
: VerticalLayout(parent)
, _window(window) {
	Ui::AddSkip(this);
	_create = AddButtonWithIcon(this, Label(tr::lng_luna_create), st::settingsButtonNoIcon);
	_choose = AddButtonWithIcon(this, Label(tr::lng_luna_choose), st::settingsButtonNoIcon);
	const auto stop = AddButtonWithIcon(this, Label(tr::lng_luna_stop), st::settingsButtonNoIcon);
	const auto view = AddButtonWithIcon(this, Label(tr::lng_luna_deleted_view), st::settingsButtonNoIcon);
	const auto logs = AddButtonWithIcon(this, Label(tr::lng_luna_logs), st::settingsButtonNoIcon);
	Ui::AddDividerText(this, _status.value());
	logs->setClickedCallback([=] {
		const auto path = LogDirectory();
		if (path.isEmpty() || !QDir(path).exists()
			|| !QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
			_window->showToast(Text(tr::lng_luna_no_logs));
		}
	});
	_create->setClickedCallback([=] {
		FileDialog::GetWritePath(this, Text(tr::lng_luna_create), u"Python (*.plugin *.py)"_q,
			u"hello_world.plugin"_q, crl::guard(this, [=](QString &&path) {
				if (!path.isEmpty() && !Core::Quitting()) {
					if (Luna::CreateExamplePlugin(path)) {
						inspect(path);
					} else {
						_window->showToast(Text(tr::lng_luna_create_failed));
					}
				}
			}));
	});

	const auto runtime = &Core::App().pluginLifecycle();
	view->setClickedCallback([=] {
		const auto session = _window->account().maybeSession();
		if (!session || !runtime->viewingDeletedText(session->uniqueId())) {
			return;
		}
		const auto account = session->uniqueId();
		const auto entries = runtime->deletedText(account);
		auto box = Box([=](not_null<Ui::GenericBox*> dialog) {
			dialog->setTitle(Label(tr::lng_luna_deleted_view));
			const auto rows = entries.isEmpty()
				? QStringList{ Text(tr::lng_luna_deleted_empty) }
				: entries;
			for (const auto &row : rows) {
				dialog->addRow(object_ptr<Ui::FlatLabel>(dialog, row, st::boxLabel));
			}
			dialog->addButton(tr::lng_close(), [=] { dialog->closeBox(); });
			connect(runtime, &Luna::Lifecycle::changed, dialog, [=] {
				if (!runtime->viewingDeletedText(account)) {
					dialog->closeBox();
				}
			});
		});
		_window->show(std::move(box));
	});
	const auto refresh = [=] {
		const auto session = _window->account().maybeSession();
		view->setDisabled(!session || !runtime->viewingDeletedText(session->uniqueId()));
		_create->setDisabled(runtime->busy() || !_path.isEmpty());
		_choose->setDisabled(runtime->busy() || !_path.isEmpty());
		stop->setDisabled(!runtime->busy());
		_status = runtime->busy() ? QFileInfo(runtime->pluginPath()).fileName() : Text(tr::lng_luna_idle);
	};
	connect(runtime, &Luna::Lifecycle::changed, this, refresh);
	connect(runtime, &Luna::Lifecycle::enabled, this, [=] {
		_window->showToast(Text(tr::lng_luna_running));
	});
	connect(runtime, &Luna::Lifecycle::stopped, this, [=](const QString &error) {
		if (!error.isEmpty() && !Core::Quitting()) {
			_window->showToast(Text(tr::lng_luna_failed) + u" "_q + error);
		}
	});
	connect(&_preview, &Luna::Preview::finished, this, [=](const QJsonObject &manifest) {
		review(manifest);
		_path.clear();
		refresh();
	});
	_choose->setClickedCallback([=] { choose(); });
	stop->setClickedCallback([=] { runtime->disable(); });
	refresh();
}

void PluginControls::choose() {
	if (!QFileInfo(PythonPath()).isExecutable()) {
		_window->showToast(Text(tr::lng_luna_runtime_missing));
		return;
	}
	FileDialog::GetOpenPath(this, Text(tr::lng_luna_choose), u"Python (*.py *.plugin)"_q,
		crl::guard(this, [=](FileDialog::OpenResult &&result) {
			if (result.paths.size() == 1) {
				inspect(result.paths.front());
			}
		}));
}

void PluginControls::inspect(const QString &path) {
	if (!_path.isEmpty() || Core::Quitting() || Core::App().pluginLifecycle().busy()) {
		return;
	}
	if (!QFileInfo(PythonPath()).isExecutable()) {
		_window->showToast(Text(tr::lng_luna_runtime_missing));
		return;
	}
	if (_preview.start(PythonPath(), path)) {
		_path = path;
		_create->setDisabled(true);
		_choose->setDisabled(true);
	}
}

void PluginControls::review(const QJsonObject &manifest) {
	if (Core::Quitting()) {
		return;
	} else if (manifest.isEmpty()) {
		_window->showToast(Text(tr::lng_luna_bad_file));
		return;
	}
	const auto path = _path;
	const auto digest = manifest.value(u"digest"_q).toString();
	const auto identity = manifest.value(u"name"_q).toString()
		+ u" ("_q + manifest.value(u"id"_q).toString() + u") "_q
		+ manifest.value(u"version"_q).toString() + u"\n"_q + path + u"\nSHA-256: "_q + digest;
	if (!manifest.value(u"rejection"_q).toString().isEmpty()) {
		auto details = QStringList();
		for (const auto &key : { u"permissions"_q, u"requirements"_q }) {
			for (const auto &item : manifest.value(key).toArray()) {
				details.push_back(item.toString());
			}
		}
		_window->show(Ui::MakeInformBox({
			.text = Text(tr::lng_luna_blocked) + u"\n"_q + identity + u"\n"_q + details.join(u", "_q),
		}));
		return;
	}
	const auto permissions = manifest.value(u"permissions"_q).toArray();
	const auto needsView = permissions == QJsonArray{ u"ui.deleted_text_view"_q };
	const auto session = base::make_weak(_window->account().maybeSession());
	if ((!permissions.isEmpty() && !needsView) || (needsView && !session)) {
		_window->showToast(Text(needsView ? tr::lng_luna_deleted_signin : tr::lng_luna_blocked));
		return;
	}
	const auto grant = needsView
		? (Text(tr::lng_luna_deleted_consent) + u"\n"_q + session->user()->name())
		: Text(tr::lng_luna_no_access);
	_window->show(Ui::MakeConfirmBox({
		.text = Text(tr::lng_luna_trust) + u"\n\n"_q + identity
			+ u"\n\n"_q + grant,
		.confirmed = crl::guard(this, [=] {
			if (needsView && (!session || session.get() != _window->account().maybeSession())) {
				_window->showToast(Text(tr::lng_luna_deleted_signin));
				return;
			}
			const auto data = LogDirectory();
			if (!Core::Quitting() && (data.isEmpty() || !Core::App().pluginLifecycle().enable(
					PythonPath(), path, digest, data, needsView ? session->uniqueId() : 0))) {
				_window->showToast(Text(tr::lng_luna_failed));
			}
		}),
		.confirmText = Label(tr::lng_luna_enable),
		.title = Label(tr::lng_luna_review),
	}));
}

class Plugins final : public Section<Plugins> {
public:
	Plugins(QWidget *parent, not_null<Window::SessionController*> controller)
	: Section(parent, controller) {
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
		AddPluginControls(content, &controller->window());
		Ui::ResizeFitChild(this, content);
	}
	rpl::producer<QString> title() override { return PluginsTitle(); }
};

} // namespace

void AddPluginControls(not_null<Ui::VerticalLayout*> content, not_null<Window::Controller*> window) {
	content->add(object_ptr<PluginControls>(content, window));
}

Type PluginsId() {
	return Plugins::Id();
}

rpl::producer<QString> PluginsTitle() {
	return Label(tr::lng_luna_title);
}

} // namespace Settings
