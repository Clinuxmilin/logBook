#include "mainwindow.h"

#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QNetworkProxyFactory>
#include <QTranslator>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("LogBook"));
    QApplication::setApplicationName(QStringLiteral("LogBook"));
    app.setWindowIcon(QIcon(QStringLiteral(":/logBook.ico")));

    // 加载随程序部署的 Qt 中文翻译，使内置对话框按钮显示中文
    QTranslator translator;
    if (translator.load(QStringLiteral("qt_zh_CN"),
                        QApplication::applicationDirPath() + QStringLiteral("/translations")))
        app.installTranslator(&translator);

    // 使用系统代理，便于公司网络环境下同步节假日
    QNetworkProxyFactory::setUseSystemConfiguration(true);

    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPointSize(10);
    // 完整字体微调 + 抗锯齿，提升小字号下的清晰度
    font.setHintingPreference(QFont::PreferFullHinting);
    font.setStyleStrategy(QFont::PreferAntialias);
    app.setFont(font);

    MainWindow window;
    window.show();
    return QApplication::exec();
}
