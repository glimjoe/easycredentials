/*
 *  Copyright (C) 2026 KeePassXC Team <team@keepassxc.org>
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

#include "RemoteProcess.h"

#include <QTemporaryDir>
#include <QUuid>

RemoteProcess::RemoteProcess(QObject* parent)
    : m_process(new QProcess(parent))
{
}

RemoteProcess::~RemoteProcess()
{
}

void RemoteProcess::setTempFileLocation(const QString& tempFile)
{
    m_tempFileLocation = tempFile;
}

void RemoteProcess::setDigestCheck(bool check)
{
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("EASYCREDENTIALS_CHECK_SHA256");
    if (check) {
        env.insert("EASYCREDENTIALS_CHECK_SHA256", "1");
    }
    m_process->setProcessEnvironment(env);
}

void RemoteProcess::start(const QString& command)
{
    const QString commandResolved = resolveTemplateVariables(command);
    QStringList cmdList = QProcess::splitCommand(commandResolved);
    if (!cmdList.isEmpty()) {
        const QString program = cmdList.takeFirst();
        m_process->start(program, cmdList);
    }

}

qint64 RemoteProcess::write(const QString& input)
{
    auto resolved = resolveTemplateVariables(input);
    return m_process->write(resolved.toUtf8());
}

bool RemoteProcess::waitForBytesWritten()
{
    return m_process->waitForBytesWritten();
}

void RemoteProcess::closeWriteChannel()
{
    m_process->closeWriteChannel();
}

bool RemoteProcess::waitForFinished(int msecs)
{
    return m_process->waitForFinished(msecs);
}

int RemoteProcess::exitCode() const
{
    return m_process->exitCode();
}

QProcess::ExitStatus RemoteProcess::exitStatus() const
{
    return m_process->exitStatus();
}

QString RemoteProcess::readOutput()
{
    return m_process->readAllStandardOutput();
}

QString RemoteProcess::readError()
{
    return m_process->readAllStandardError();
}

void RemoteProcess::kill() const
{
    m_process->kill();
    m_process->waitForFinished(1000);
}

QString RemoteProcess::resolveTemplateVariables(const QString& input) const
{
    QString resolved = input;
    return resolved.replace("{TEMP_DATABASE}", m_tempFileLocation);
}
