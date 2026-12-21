#include "ProtocolParser.h"

#include <QtEndian>

namespace {
constexpr quint16 maximumPayloadSize = 1024;
}

ProtocolParser::ProtocolParser(QObject *parent)
    : QObject(parent)
{
}

void ProtocolParser::appendData(const QByteArray &data)
{
    buffer_.append(data);
    while (buffer_.size() >= 2) {
        const auto *bytes = reinterpret_cast<const uchar *>(buffer_.constData());
        const quint16 payloadSize = qFromBigEndian<quint16>(bytes);
        if (payloadSize == 0 || payloadSize > maximumPayloadSize) {
            buffer_.remove(0, 1);
            continue;
        }
        const qsizetype frameSize = static_cast<qsizetype>(payloadSize) + 2;
        // if the current frame is not compeleted received, return.
        if (buffer_.size() < frameSize) {
            return;
        }
        const QByteArray payload = buffer_.mid(2, payloadSize);
        buffer_.remove(0, frameSize);
        emit packetReceived(payload);
    }
}

void ProtocolParser::clear()
{
    buffer_.clear();
}

QByteArray ProtocolParser::frame(const QByteArray &payload)
{
    if (payload.size() > 65535) {
        return {};
    }
    QByteArray result(2, Qt::Uninitialized);
    qToBigEndian<quint16>(static_cast<quint16>(payload.size()),
                          reinterpret_cast<uchar *>(result.data()));
    result.append(payload);
    return result;
}

