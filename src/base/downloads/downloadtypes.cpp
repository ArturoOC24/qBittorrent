/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent Modern UI fork contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "downloadtypes.h"

using namespace Qt::Literals::StringLiterals;

QString Download::engineId(const EngineType engine)
{
    switch (engine)
    {
    case EngineType::GalleryDl:
        return u"gallerydl"_s;
    case EngineType::YtDlp:
    default:
        return u"ytdlp"_s;
    }
}

Download::EngineType Download::engineFromId(const QString &id)
{
    return (id == u"gallerydl") ? EngineType::GalleryDl : EngineType::YtDlp;
}

QJsonObject Download::MediaDownloadParams::toJson() const
{
    return {
        {u"id"_s, id},
        {u"url"_s, url},
        {u"engine"_s, engineId(engine)},
        {u"name"_s, name},
        {u"savePath"_s, savePath.toString()},
        {u"tempPath"_s, tempPath.toString()},
        {u"format"_s, selection},
        {u"contentPath"_s, contentPath.toString()},
        {u"finalFile"_s, finalFile.toString()},
        {u"addedOn"_s, addedOn.toString(Qt::ISODate)},
        {u"completedOn"_s, completedOn.toString(Qt::ISODate)},
        {u"info"_s, info},
        {u"requestedFormats"_s, requestedFormats},
        {u"availableFormats"_s, availableFormats}
    };
}

Download::MediaDownloadParams Download::MediaDownloadParams::fromJson(const QJsonObject &obj)
{
    MediaDownloadParams params;
    params.id = obj.value(u"id"_s).toString();
    params.url = obj.value(u"url"_s).toString();
    params.engine = engineFromId(obj.value(u"engine"_s).toString());
    params.name = obj.value(u"name"_s).toString();
    params.savePath = Path(obj.value(u"savePath"_s).toString());
    params.tempPath = Path(obj.value(u"tempPath"_s).toString());
    params.selection = obj.value(u"format"_s).toString();
    params.contentPath = Path(obj.value(u"contentPath"_s).toString());
    params.finalFile = Path(obj.value(u"finalFile"_s).toString());
    params.addedOn = QDateTime::fromString(obj.value(u"addedOn"_s).toString(), Qt::ISODate);
    params.completedOn = QDateTime::fromString(obj.value(u"completedOn"_s).toString(), Qt::ISODate);
    params.info = obj.value(u"info"_s).toObject();
    params.requestedFormats = obj.value(u"requestedFormats"_s).toArray();
    params.availableFormats = obj.value(u"availableFormats"_s).toArray();
    return params;
}
