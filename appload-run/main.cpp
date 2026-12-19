// appload-run: runs an AppLoad application on a PC, with its real backend.
//
// Stands in for AppLoad inside xochitl: provides the net.asivery.AppLoad QML
// module, starts backend/entry with a SOCK_SEQPACKET socket and relays
// messages between it and the frontend, using the same protocol.
//
// With --control SOCKET the app stays open and takes commands, which
// appload-run --send SOCKET COMMAND... sends.

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QResource>
#include <QSocketNotifier>
#include <QTest>
#include <QTimer>

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstring>
#include <vector>

namespace {

constexpr int MSG_TERMINATE = -1;
constexpr int MSG_NEW_FRONTEND = -2;
constexpr int MAX_MESSAGE_LENGTH = 10485760;

struct Header
{
    int type;
    int length;
};

class AppLoadEndpoint;

// The backend process and its socket; one per application, like in AppLoad
class Backend : public QObject
{
    Q_OBJECT
public:
    static Backend *instance()
    {
        static Backend backend;
        return &backend;
    }

    bool start(const QString &appDir, const QString &appId)
    {
        m_socketPath = QDir::temp().filePath("appload-run-" + appId + ".sock");
        const QByteArray path = m_socketPath.toLocal8Bit();
        unlink(path.constData());

        m_listenFd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
        sockaddr_un address = {};
        address.sun_family = AF_UNIX;
        strncpy(address.sun_path, path.constData(), sizeof address.sun_path - 1);
        if (m_listenFd == -1 || bind(m_listenFd, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0 || listen(m_listenFd, 1) != 0) {
            qWarning("appload-run: can't listen on %s: %s", path.constData(), strerror(errno));
            return false;
        }
        auto *notifier = new QSocketNotifier(m_listenFd, QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, &Backend::accept);

        m_process.setWorkingDirectory(appDir);
        m_process.setProcessChannelMode(QProcess::ForwardedChannels);
        connect(&m_process, &QProcess::finished, this, [](int code) {
            qInfo("appload-run: backend exited with code %d", code);
        });
        m_process.start(QDir(appDir).filePath("backend/entry"), { m_socketPath });
        if (!m_process.waitForStarted()) {
            qWarning("appload-run: can't start backend/entry: %s", qPrintable(m_process.errorString()));
            return false;
        }
        return true;
    }

    void addEndpoint(AppLoadEndpoint *endpoint)
    {
        m_endpoints.push_back(endpoint);
        announceFrontends();
    }

    void removeEndpoint(AppLoadEndpoint *endpoint)
    {
        std::erase(m_endpoints, endpoint);
    }

    void send(int type, const QString &contents)
    {
        if (m_fd == -1) {
            qWarning("appload-run: backend isn't connected, dropping message %d", type);
            return;
        }
        const QByteArray bytes = contents.toUtf8();
        const Header header = { type, int(bytes.size()) };
        ::send(m_fd, &header, sizeof header, 0);
        ::send(m_fd, bytes.constData(), bytes.size(), 0);
    }

    void terminate()
    {
        if (m_process.state() == QProcess::NotRunning) {
            return;
        }
        send(MSG_TERMINATE, "close");
        if (!m_process.waitForFinished(2000)) {
            m_process.kill();
            m_process.waitForFinished();
        }
        unlink(m_socketPath.toLocal8Bit().constData());
    }

private:
    void accept()
    {
        m_fd = ::accept(m_listenFd, nullptr, nullptr);
        if (m_fd == -1) {
            return;
        }
        auto *notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, &Backend::receive);
        announceFrontends();
    }

    void announceFrontends()
    {
        if (m_fd != -1 && !m_endpoints.empty()) {
            send(MSG_NEW_FRONTEND, QString::number(m_endpoints.size()));
        }
    }

    void receive();

    QProcess m_process;
    QString m_socketPath;
    int m_listenFd = -1;
    int m_fd = -1;
    std::vector<AppLoadEndpoint *> m_endpoints;
    std::vector<char> m_buffer = std::vector<char>(MAX_MESSAGE_LENGTH);
};

// The AppLoad QML element, as provided by AppLoad's net.asivery.AppLoad module
class AppLoadEndpoint : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString applicationID READ applicationID WRITE setApplicationID NOTIFY applicationIDChanged)
public:
    ~AppLoadEndpoint() override { Backend::instance()->removeEndpoint(this); }

    QString applicationID() const { return m_applicationID; }
    void setApplicationID(const QString &id)
    {
        if (id == m_applicationID) {
            return;
        }
        m_applicationID = id;
        emit applicationIDChanged();
        Backend::instance()->addEndpoint(this);
    }

    Q_INVOKABLE void sendMessage(int type, const QString &contents) { Backend::instance()->send(type, contents); }
    Q_INVOKABLE void terminate()
    {
        Backend::instance()->terminate();
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    }

signals:
    void applicationIDChanged();
    void messageReceived(int type, const QString &contents);

private:
    QString m_applicationID;
};

void Backend::receive()
{
    Header header;
    if (recv(m_fd, &header, sizeof header, 0) < ssize_t(sizeof header)) {
        qInfo("appload-run: backend disconnected");
        static_cast<QSocketNotifier *>(sender())->setEnabled(false);
        close(m_fd);
        m_fd = -1;
        return;
    }
    if (header.length < 0 || header.length > MAX_MESSAGE_LENGTH) {
        qWarning("appload-run: invalid message length %d", header.length);
        return;
    }
    // The backend may skip the contents packet when it's empty
    ssize_t received = 0;
    if (header.length > 0) {
        received = recv(m_fd, m_buffer.data(), header.length, 0);
    }
    const QString contents = QString::fromUtf8(m_buffer.data(), std::max<ssize_t>(received, 0));
    for (AppLoadEndpoint *endpoint : m_endpoints) {
        emit endpoint->messageReceived(header.type, contents);
    }
}

bool socketAddress(const QByteArray &path, sockaddr_un &address)
{
    address = {};
    address.sun_family = AF_UNIX;
    if (path.isEmpty() || size_t(path.size()) >= sizeof address.sun_path) {
        return false;
    }
    memcpy(address.sun_path, path.constData(), path.size());
    return true;
}

// Points as "X,Y", separated by colons; empty when one of them is invalid
QList<QPointF> parsePoints(const QString &text)
{
    QList<QPointF> points;
    for (const QString &part : text.split(':')) {
        const QStringList xy = part.split(',');
        bool xOk = false, yOk = false;
        const QPointF point(xy.value(0).toDouble(&xOk), xy.value(1).toDouble(&yOk));
        if (xy.size() != 2 || !xOk || !yOk) {
            return {};
        }
        points.append(point);
    }
    return points;
}

// A simulated pen stroke, or a click when there's a single point. xochitl
// delivers the pen as mouse events too.
void playStroke(QWindow *window, const QList<QPointF> &points)
{
    auto at = [](QPointF point) { return point.toPoint(); };
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, at(points.first()));
    // Interpolate so the app sees a continuous stroke
    for (int p = 1; p < points.size(); p++) {
        for (int step = 1; step <= 8; step++) {
            QTest::mouseMove(window, at(points[p - 1] + (points[p] - points[p - 1]) * step / 8), 5);
        }
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, at(points.last()), 5);
}

// Runs one --control command and returns its answer: "ok", or an error
QString runCommand(QQuickWindow *window, const QString &command)
{
    const QString name = command.section(' ', 0, 0);
    const QString argument = command.section(' ', 1);
    if (name == "tap" || name == "stroke") {
        const QList<QPointF> points = parsePoints(argument);
        if (points.isEmpty() || (name == "tap" && points.size() != 1)) {
            return "invalid point: " + argument;
        }
        for (const QPointF &point : points) {
            if (!QRect(QPoint(0, 0), window->size()).contains(point.toPoint())) {
                return QString("outside the %1x%2 window: %3").arg(window->width()).arg(window->height()).arg(argument);
            }
        }
        playStroke(window, points);
        // Let the app and its backend react before the next command
        QTest::qWait(400);
        return "ok";
    }
    if (name == "screenshot") {
        return window->grabWindow().save(argument) ? "ok" : "can't save " + argument;
    }
    if (name == "quit") {
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        return "ok";
    }
    return "unknown command: " + name;
}

// Listens for --control commands: one packet each, answered by one packet
bool listenForCommands(const QString &path, QQuickWindow *window)
{
    const QByteArray localPath = path.toLocal8Bit();
    sockaddr_un address;
    const int listenFd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (listenFd == -1 || !socketAddress(localPath, address)) {
        qCritical("appload-run: invalid control socket %s", localPath.constData());
        return false;
    }
    unlink(localPath.constData());
    if (bind(listenFd, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0 || listen(listenFd, 8) != 0) {
        qCritical("appload-run: can't listen on %s: %s", localPath.constData(), strerror(errno));
        return false;
    }
    auto *notifier = new QSocketNotifier(listenFd, QSocketNotifier::Read, window);
    QObject::connect(notifier, &QSocketNotifier::activated, window, [listenFd, window, notifier] {
        const int fd = accept4(listenFd, nullptr, nullptr, SOCK_CLOEXEC);
        if (fd == -1) {
            return;
        }
        const timeval timeout = { 2, 0 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
        // Commands run the event loop: don't start another one meanwhile
        notifier->setEnabled(false);
        char buffer[8192];
        const ssize_t length = recv(fd, buffer, sizeof buffer, 0);
        if (length > 0) {
            const QByteArray answer = runCommand(window, QString::fromLocal8Bit(buffer, length)).toLocal8Bit();
            ::send(fd, answer.constData(), answer.size(), MSG_NOSIGNAL);
        }
        close(fd);
        notifier->setEnabled(true);
    });
    return true;
}

// appload-run --send SOCKET COMMAND...: the other side of --control
int sendCommand(int argc, char *argv[])
{
    if (argc < 4) {
        fprintf(stderr, "Usage: appload-run --send SOCKET COMMAND...\n");
        return 1;
    }
    QByteArray command = argv[3];
    for (int i = 4; i < argc; i++) {
        command += ' ';
        command += argv[i];
    }
    sockaddr_un address;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd == -1 || !socketAddress(argv[2], address) || connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0) {
        fprintf(stderr, "appload-run: no app is listening on %s\n", argv[2]);
        return 1;
    }
    const timeval timeout = { 30, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    char answer[8192];
    const ssize_t length = send(fd, command.constData(), command.size(), MSG_NOSIGNAL) == -1
        ? -1 : recv(fd, answer, sizeof answer, 0);
    if (length <= 0) {
        fprintf(stderr, "appload-run: no answer, the app closed or is stuck\n");
        return 1;
    }
    if (QByteArray(answer, length) != "ok") {
        fprintf(stderr, "appload-run: %.*s\n", int(length), answer);
        return 1;
    }
    return 0;
}

QSize parseSize(const QString &size)
{
    if (size == "move") {
        return { 954, 1696 };
    }
    if (size == "pro") {
        return { 1620, 2160 };
    }
    const QStringList parts = size.split('x');
    if (parts.size() == 2) {
        return { parts[0].toInt(), parts[1].toInt() };
    }
    return {};
}

} // namespace

int main(int argc, char *argv[])
{
    if (argc > 1 && strcmp(argv[1], "--send") == 0) {
        return sendCommand(argc, argv);
    }
    // Qt logs to journald when it can; keep the app's and our messages in the terminal
    if (qEnvironmentVariableIsEmpty("QT_FORCE_STDERR_LOGGING")) {
        qputenv("QT_FORCE_STDERR_LOGGING", "1");
    }
    // Qt's QML disk cache doesn't notice files changing inside a rebuilt
    // resources.rcc, and would keep running the old frontend
    if (qEnvironmentVariableIsEmpty("QML_DISABLE_DISK_CACHE")) {
        qputenv("QML_DISABLE_DISK_CACHE", "1");
    }
    QGuiApplication app(argc, argv);
    app.setApplicationName("appload-run");

    QCommandLineParser parser;
    parser.setApplicationDescription("Runs an AppLoad application on a PC, with its backend");
    parser.addHelpOption();
    parser.addPositionalArgument("app", "Installed application directory, with manifest.json and resources.rcc");
    parser.addOption({ "size", "Window size: move (default), pro or WIDTHxHEIGHT.", "size", "move" });
    parser.addOption({ "screenshot", "Save a screenshot to <file> and quit.", "file" });
    parser.addOption({ "delay", "Milliseconds to wait before the taps and screenshot (default 2000).", "ms", "2000" });
    parser.addOption({ "tap", "Click at X,Y before the screenshot; repeatable, 400ms apart.", "x,y" });
    parser.addOption({ "stroke", "Drag through X1,Y1:X2,Y2:... like a pen stroke; repeatable, run after the taps, 400ms apart.", "points" });
    parser.addOption({ "control", "Take commands on this Unix socket: tap X,Y, stroke X1,Y1:X2,Y2:..., screenshot FILE or quit. Send them with: appload-run --send SOCKET COMMAND...", "socket" });
    parser.process(app);

    if (parser.positionalArguments().size() != 1) {
        parser.showHelp(1);
    }
    const QString appDir = QDir(parser.positionalArguments().first()).absolutePath();
    const QSize size = parseSize(parser.value("size"));
    if (size.isEmpty()) {
        qCritical("appload-run: invalid size %s", qPrintable(parser.value("size")));
        return 1;
    }

    QFile manifestFile(QDir(appDir).filePath("manifest.json"));
    if (!manifestFile.open(QIODevice::ReadOnly)) {
        qCritical("appload-run: no manifest.json in %s", qPrintable(appDir));
        return 1;
    }
    const QJsonObject manifest = QJsonDocument::fromJson(manifestFile.readAll()).object();
    const QString id = manifest.value("id").toString();
    const QString entry = manifest.value("entry").toString();

    if (!QResource::registerResource(QDir(appDir).filePath("resources.rcc"), "/app")) {
        qCritical("appload-run: can't load resources.rcc from %s", qPrintable(appDir));
        return 1;
    }
    qmlRegisterType<AppLoadEndpoint>("net.asivery.AppLoad", 1, 0, "AppLoad");

    QQmlApplicationEngine engine;
    // Stand-ins for xochitl's own QML modules, installed next to the binary
    engine.addImportPath(QCoreApplication::applicationDirPath() + "/../share/appload-run/stubs");
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] { Backend::instance()->terminate(); });

    // Like AppLoad's window: the application's root item fills it, and gets
    // its unloading() function called when closed
    const QByteArray windowQml = R"(
        import QtQuick
        Window {
            id: window
            property url entry
            color: "white"
            visible: true
            Loader {
                id: loader
                anchors.fill: parent
                source: window.entry
            }
            onClosing: {
                if (loader.item && typeof loader.item.unloading === "function") {
                    loader.item.unloading()
                }
            }
        }
    )";
    QQmlComponent component(&engine);
    component.setData(windowQml, QUrl::fromLocalFile(QDir(appDir).filePath("appload-run-window.qml")));
    auto *window = qobject_cast<QQuickWindow *>(component.createWithInitialProperties({
        { "entry", QUrl("qrc:/app" + entry) },
        { "width", size.width() },
        { "height", size.height() },
        { "title", manifest.value("name").toString() },
    }));
    if (!window) {
        qCritical("appload-run: %s", qPrintable(component.errorString()));
        return 1;
    }
    if (manifest.value("loadsBackend").toBool() && !Backend::instance()->start(appDir, id)) {
        delete window;
        return 1;
    }

    // Simulated clicks and pen strokes, for testing without a tablet
    QList<QList<QPointF>> strokes;
    for (const QString &text : parser.values("tap") + parser.values("stroke")) {
        strokes.append(parsePoints(text));
        if (strokes.last().isEmpty()) {
            qCritical("appload-run: invalid point in %s", qPrintable(text));
            delete window;
            return 1;
        }
    }
    const int delay = parser.value("delay").toInt();
    for (int i = 0; i < strokes.size(); i++) {
        QTimer::singleShot(delay + i * 400, window, [window, points = strokes[i]] {
            playStroke(window, points);
        });
    }

    if (parser.isSet("screenshot")) {
        const QString path = parser.value("screenshot");
        QTimer::singleShot(delay + strokes.size() * 400 + 1500, window, [window, path] {
            if (!window->grabWindow().save(path)) {
                qWarning("appload-run: can't save %s", qPrintable(path));
            }
            QCoreApplication::quit();
        });
    }

    if (parser.isSet("control") && !listenForCommands(parser.value("control"), window)) {
        delete window;
        return 1;
    }

    const int result = app.exec();
    delete window;
    return result;
}

#include "main.moc"
