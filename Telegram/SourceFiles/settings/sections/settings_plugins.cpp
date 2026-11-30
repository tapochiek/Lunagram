#include "settings/sections/settings_plugins.h"

#include "core/application.h"
#include "core/file_utilities.h"
#include "lang/lang_file_parser.h"
#include "native/lifecycle.h"
#include "native/preview.h"
#include "settings/settings_common_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_settings.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFileInfo>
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

class Plugins final : public Section<Plugins> {
public:
	Plugins(QWidget *parent, not_null<Window::SessionController*> controller);
	rpl::producer<QString> title() override { return PluginsTitle(); }

private:
	void choose();
	void review(const QJsonObject &manifest);

	Ui::SettingsButton *_choose = nullptr;
	Luna::Preview _preview;
	QString _path;
	rpl::variable<QString> _status;
};

Plugins::Plugins(QWidget *parent, not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	Ui::AddSkip(content);
	_choose = AddButtonWithIcon(content, Label(tr::lng_luna_choose), st::settingsButtonNoIcon);
	const auto stop = AddButtonWithIcon(content, Label(tr::lng_luna_stop), st::settingsButtonNoIcon);
	Ui::AddDividerText(content, _status.value());
	Ui::ResizeFitChild(this, content);

	const auto runtime = &Core::App().pluginLifecycle();
	const auto refresh = [=] {
		_choose->setDisabled(runtime->busy() || !_path.isEmpty());
		stop->setDisabled(!runtime->busy());
		_status = runtime->busy() ? QFileInfo(runtime->pluginPath()).fileName() : Text(tr::lng_luna_idle);
	};
	connect(runtime, &Luna::Lifecycle::changed, this, refresh);
	connect(runtime, &Luna::Lifecycle::stopped, this, [=](const QString &error) {
		if (!error.isEmpty() && !Core::Quitting()) {
			controller->showToast(Text(tr::lng_luna_failed) + u" "_q + error);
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

void Plugins::choose() {
	if (!QFileInfo(PythonPath()).isExecutable()) {
		controller()->showToast(Text(tr::lng_luna_runtime_missing));
		return;
	}
	FileDialog::GetOpenPath(this, Text(tr::lng_luna_choose), u"Python (*.py *.plugin)"_q,
		crl::guard(this, [=](FileDialog::OpenResult &&result) {
			if (result.paths.size() == 1 && _path.isEmpty() && !Core::Quitting()) {
				_path = result.paths.front();
				_choose->setDisabled(true);
				if (!_preview.start(PythonPath(), _path)) {
					_path.clear();
					_choose->setDisabled(Core::App().pluginLifecycle().busy());
				}
			}
		}));
}

void Plugins::review(const QJsonObject &manifest) {
	if (Core::Quitting()) {
		return;
	} else if (manifest.isEmpty()) {
		controller()->showToast(Text(tr::lng_luna_bad_file));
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
		controller()->show(Ui::MakeInformBox({
			.text = Text(tr::lng_luna_blocked) + u"\n"_q + identity + u"\n"_q + details.join(u", "_q),
		}));
		return;
	}
	controller()->show(Ui::MakeConfirmBox({
		.text = Text(tr::lng_luna_trust) + u"\n\n"_q + identity
			+ u"\n\n"_q + Text(tr::lng_luna_no_access),
		.confirmed = crl::guard(this, [=] {
			const auto data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
			if (!Core::Quitting() && (data.isEmpty() || !Core::App().pluginLifecycle().enable(
					PythonPath(), path, digest, data + u"/Lunagram/plugins/logs"_q))) {
				controller()->showToast(Text(tr::lng_luna_failed));
			}
		}),
		.confirmText = Label(tr::lng_luna_enable),
		.title = Label(tr::lng_luna_review),
	}));
}

} // namespace

Type PluginsId() {
	return Plugins::Id();
}

rpl::producer<QString> PluginsTitle() {
	return Label(tr::lng_luna_title);
}

} // namespace Settings
