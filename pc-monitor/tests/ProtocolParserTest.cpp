#include "device/DeviceSession.h"
#include "protocol/ProtocolParser.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>

namespace {
    /**
     * @brief 检查测试条件，并在条件不成立时输出错误信息
     * @param condition 需要验证的测试条件
     * @param message 条件不成立时输出的错误信息
     * @retval true 测试条件成立
     * @retval false 测试条件不成立
     */
    bool require(bool condition, const char *message)
    {
        if (!condition) {
            std::cerr << message << '\n';
        }
        return condition;
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    ProtocolParser parser;
    QList<QByteArray> packets;
    QObject::connect(&parser, &ProtocolParser::packetReceived,
                     [&packets](const QByteArray &payload) { packets.append(payload); });

    const QByteArray first = R"({"type":"first"})";
    const QByteArray second = R"({"type":"second"})";
    const QByteArray framed = ProtocolParser::frame(first) + ProtocolParser::frame(second);
    parser.appendData(framed.left(1));
    parser.appendData(framed.mid(1, 5));
    parser.appendData(framed.mid(6));
    if (!require(packets.size() == 2, "split/sticky frame parsing failed") ||
        !require(packets.at(0) == first && packets.at(1) == second, "payload mismatch")) {
        return 1;
    }

    packets.clear();
    parser.clear();
    parser.appendData(QByteArrayLiteral("ESP-ROM:esp32s3\r\n") + ProtocolParser::frame(first));
    if (!require(packets.size() == 1 && packets.first() == first,
                 "parser failed to recover from UART0 boot output")) {
        return 1;
    }

    DeviceSession session;
    bool updated = false;
    QObject::connect(&session, &DeviceSession::statusUpdated,
                     [&updated](const DeviceStatus &) { updated = true; });
    const QJsonObject status{
        {QStringLiteral("type"), QStringLiteral("status")},
        {QStringLiteral("device"), QStringLiteral("ESP32S3-test")},
        {QStringLiteral("uptime"), 1234},
        {QStringLiteral("temperature"), 42.5},
        {QStringLiteral("cpu"), QJsonObject{{QStringLiteral("core0"), 10.0},
                                             {QStringLiteral("core1"), 20.0},
                                             {QStringLiteral("freq"), 240},
                                             {QStringLiteral("chip"), QJsonObject{
                                                  {QStringLiteral("model"), QStringLiteral("ESP32-S3")},
                                                  {QStringLiteral("cores"), 2},
                                                  {QStringLiteral("revision"), 101},
                                                  {QStringLiteral("features"), 18}}}}},
        {QStringLiteral("memory"), QJsonObject{{QStringLiteral("heapFree"), 100000},
                                                {QStringLiteral("heapMinimum"), 90000},
                                                {QStringLiteral("flashSize"), 8388608},
                                                {QStringLiteral("psramSize"), 8388608}}}
    };
    session.onPacketReceived(QJsonDocument(status).toJson(QJsonDocument::Compact));
    if (!require(updated, "status signal missing") ||
        !require(session.status().online, "device should be online") ||
        !require(session.status().deviceId == QStringLiteral("ESP32S3-test"), "device id mismatch") ||
        !require(session.status().freeHeap == 100000, "heap value mismatch") ||
        !require(session.status().chipModel == QStringLiteral("ESP32-S3") &&
                 session.status().chipCores == 2 && session.status().chipRevision == 101 &&
                 session.status().chipFeatures == 18, "chip info mismatch") ||
        !require(session.status().flashSize == 8388608 &&
                 session.status().psramSize == 8388608, "memory capacity mismatch")) {
        return 1;
    }
    QString receivedLog;
    QObject::connect(&session, &DeviceSession::logReceived,
                     [&receivedLog](const QString &level, const QString &tag,
                                    const QString &message) {
                         receivedLog = level + QStringLiteral("/") + tag +
                                       QStringLiteral("/") + message;
                     });
    session.onPacketReceived(QByteArrayLiteral(
        "{\"type\":\"log\",\"level\":\"INFO\",\"tag\":\"Telemetry\",\"message\":\"ready\"}"));
    if (!require(receivedLog == QStringLiteral("INFO/Telemetry/ready"),
                 "log signal missing or fields incorrect")) {
        return 1;
    }
    return 0;
}

