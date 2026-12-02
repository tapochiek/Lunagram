#include "example_plugin.h"

#include <QtCore/QFile>
#include <QtCore/QFileInfo>

// Referencing the resource initializer also retains its object in a static link.
static void InitExampleResource() {
	static const auto initialized = [] {
		Q_INIT_RESOURCE(luna_example);
		return true;
	}();
	(void)initialized;
}

namespace Luna {

bool CreateExamplePlugin(const QString &path) {
	const auto extension = QFileInfo(path).suffix().toLower();
	if (extension != QStringLiteral("plugin") && extension != QStringLiteral("py")) {
		return false;
	}
	InitExampleResource();
	QFile resource(QStringLiteral(":/examples/hello_world.plugin"));
	if (!resource.open(QIODevice::ReadOnly)) {
		return false;
	}
	const auto source = resource.readAll();
	QFile output(path);
	if (source.isEmpty() || !output.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
		return false;
	}
	if (output.write(source) != source.size() || !output.flush()) {
		output.remove();
		return false;
	}
	return true;
}

} // namespace Luna
