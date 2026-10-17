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

#include "mediaformatpresets.h"

using namespace Qt::Literals::StringLiterals;

QString MediaFormatPreset::label() const
{
    return tr(labelSource);
}

const QList<MediaFormatPreset> &MediaFormatPreset::all()
{
    static const QList<MediaFormatPreset> presets {
        {QT_TR_NOOP("Best available"), {}},
        {QT_TR_NOOP("Up to 2160p (4K)"), u"bv*[height<=2160]+ba/b[height<=2160]/b"_s},
        {QT_TR_NOOP("Up to 1440p"), u"bv*[height<=1440]+ba/b[height<=1440]/b"_s},
        {QT_TR_NOOP("Up to 1080p"), u"bv*[height<=1080]+ba/b[height<=1080]/b"_s},
        {QT_TR_NOOP("Up to 720p"), u"bv*[height<=720]+ba/b[height<=720]/b"_s},
        {QT_TR_NOOP("Up to 480p"), u"bv*[height<=480]+ba/b[height<=480]/b"_s},
        {QT_TR_NOOP("Audio only"), u"ba/b"_s},
        {QT_TR_NOOP("Custom"), {}}
    };
    return presets;
}

int MediaFormatPreset::customIndex()
{
    return static_cast<int>(all().size() - 1);
}

int MediaFormatPreset::indexOf(const QString &format)
{
    for (int i = 0; i < customIndex(); ++i)
    {
        if (all().at(i).format == format)
            return i;
    }
    return customIndex();
}
