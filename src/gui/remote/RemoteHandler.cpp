/*
 *  Copyright (C) 2023 KeePassXC Team <team@keepassxc.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "RemoteHandler.h"

#include "RemoteProcess.h"
#include "RemoteSettings.h"

#include "core/AsyncTask.h"
#include "core/Database.h"

#include <QCryptographicHash>
#include <QFile>

std::function<QScopedPointer<RemoteProcess>(QObject*)> RemoteHandler::m_createRemoteProcess([](QObject* parent) {
    return QScopedPointer<RemoteProcess>(new RemoteProcess(parent));
});

RemoteHandler::RemoteHandler(QObject* parent)
    : QObject(parent)
{
}

void RemoteHandler::setRemoteProcessFunc(std::function<QScopedPointer<RemoteProcess>(QObject*)> func)
{
    m_createRemoteProcess = std::move(func);
}

RemoteHandler::RemoteResult RemoteHandler::download(const RemoteParams* params)
{
    return AsyncTask::runAndWaitForFuture([params] { return downloadFile(params, false); });
}

QByteArray RemoteHandler::fileDigest(const QString& path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
        return {};
    }
    return hash.result().toHex();
}

QFuture<RemoteHandler::RemoteResult> RemoteHandler::checkForChanges(const RemoteParams& params, const QByteArray& previous)
{
    return QtConcurrent::run([params, previous] {
        if (previous.size() == 64) {
            auto probe = downloadFile(&params, true);
            QFile file(probe.filePath);
            if (probe.success && file.open(QIODevice::ReadOnly)) {
                if (file.size() <= 66 && file.readAll().trimmed().toLower() == previous) {
                    probe.unchanged = true;
                    return probe;
                }
                // Older helpers ignore the hint and return the actual KDBX. Reuse that download.
                if (file.peek(8) == QByteArray::fromHex("03d9a29a67fb4bb5")) {
                    probe.unchanged = probe.sha256 == previous;
                    return probe;
                }
            }
        }
        return downloadFile(&params, false);
    });
}

RemoteHandler::RemoteResult RemoteHandler::downloadFile(const RemoteParams* params, bool check)
{
    RemoteResult result;
    if (!params) {
        result.success = false;
        result.errorMessage = tr("Invalid download parameters provided.");
        return result;
    }

    result.temporaryDir = QSharedPointer<QTemporaryDir>::create();
    if (!result.temporaryDir->isValid()) {
        result.errorMessage = tr("Could not create a private temporary directory.");
        return result;
    }
    auto filePath = result.temporaryDir->filePath("database.kdbx");
    auto remoteProcess = m_createRemoteProcess(nullptr); // use nullptr parent, otherwise there is a warning
    remoteProcess->setTempFileLocation(filePath);
    remoteProcess->setDigestCheck(check);
    remoteProcess->start(params->downloadCommand);
    if (!params->downloadInput.isEmpty()) {
        remoteProcess->write(params->downloadInput + "\n");
    }
    remoteProcess->closeWriteChannel();

    bool finished = remoteProcess->waitForFinished(params->downloadTimeoutMsec);
    int statusCode = remoteProcess->exitCode();

    // TODO: For future use
    result.stdOutput = remoteProcess->readOutput();
    result.stdError = remoteProcess->readError();

    if (finished && remoteProcess->exitStatus() == QProcess::NormalExit && statusCode == 0) {
        // Check if the file actually downloaded
        QFileInfo fileInfo(filePath);
        if (!fileInfo.exists() || fileInfo.size() == 0) {
            result.success = false;
            result.errorMessage = tr("Command `%1` failed to download database.").arg(params->downloadCommand);
        } else {
            result.success = true;
            result.filePath = filePath;
            result.sha256 = fileDigest(filePath);
        }
    } else if (finished) {
        result.success = false;
        result.errorMessage =
            tr("Command `%1` exited with status code: %2").arg(params->downloadCommand).arg(statusCode);
    } else {
        remoteProcess->kill();
        result.success = false;
        result.errorMessage =
            tr("Command `%1` did not finish in time. Process was killed.").arg(params->downloadCommand);
    }

    return result;
}

RemoteHandler::RemoteResult RemoteHandler::upload(const QString& filePath, const RemoteParams* params)
{
    return AsyncTask::runAndWaitForFuture([filePath, params] {
        RemoteResult result;
        if (!params) {
            result.success = false;
            result.errorMessage = tr("Invalid database pointer or upload parameters provided.");
            return result;
        }

        auto remoteProcess = m_createRemoteProcess(nullptr); // use nullptr parent, otherwise there is a warning
        remoteProcess->setTempFileLocation(filePath);
        remoteProcess->start(params->uploadCommand);
        if (!params->uploadInput.isEmpty()) {
            remoteProcess->write(params->uploadInput + "\n");
        }
        remoteProcess->closeWriteChannel();

        bool finished = remoteProcess->waitForFinished(params->uploadTimeoutMsec);
        int statusCode = remoteProcess->exitCode();

        // TODO: For future use
        result.stdOutput = remoteProcess->readOutput();
        result.stdError = remoteProcess->readError();

        if (finished && remoteProcess->exitStatus() == QProcess::NormalExit && statusCode == 0) {
            result.success = true;
        } else if (finished) {
            result.success = false;
            result.errorMessage = tr("Failed to upload merged database. Command `%1` exited with status code: %2")
                                      .arg(params->uploadCommand)
                                      .arg(statusCode);
        } else {
            remoteProcess->kill();
            result.success = false;
            result.errorMessage =
                tr("Failed to upload merged database. Command `%1` did not finish in time. Process was killed.")
                    .arg(params->uploadCommand);
        }

        return result;
    });
}
