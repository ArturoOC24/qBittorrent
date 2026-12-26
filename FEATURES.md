# Fork features: requirements for review

This document lists what this fork is meant to do, as requested by its owner. It
describes behavior, not implementation, so that a reviewer can check each feature
again on a new branch and choose a better design where one exists.

How to use it:

- Treat each bullet as an expectation to verify in the running application.
- Do not assume the current code is correct, or that its design must be kept.
- "Past problems" are bugs found while testing. Each one is a regression check.

Branches: `master` has the interface, layout and build changes (sections 2 to 4).
`media-downloads` adds media downloads and duplicate handling (sections 5 to 8)
and is not merged or pushed.

## 1. General principles

- A custom qBittorrent that stays close to upstream and keeps upstream features.
- Keep everything native. Avoid new libraries for the interface.
- New features look and behave like the torrent equivalents: same table style,
  details panel, context menu, keyboard shortcuts, toolbar and dialogs.
- Reuse torrent settings where they make sense, with optional separate overrides.
- Unwanted features are removed at compile time, not only hidden. The goal is a
  lighter program that starts faster.
- Windows is the platform the owner uses and tests.

## 2. Interface

- Modern dark theme with consistent colors. No leftover black or gray areas.
  Custom themes keep working.
- Native custom title bar: move, resize from every edge (including the top),
  minimize, maximize, double-click, Windows 11 Snap Layouts and button hover.
- Vertical toolbar on the left. The search and filter bar stays above the list
  and must not make the toolbar wider.
- Table: readable headers and sort indicator; the header color continues past the
  last column; comfortable row height; optional compact rows.
- Details area shown as a card that can be collapsed, with a piece map. Its
  background matches the table and its margins are even.
- Floating speed graph inside the list area, which can be shown or hidden. It
  also shows disk activity.
- Windows taskbar progress and jump list.
- "Speed in title bar" works with the custom title bar.
- The View menu can hide: toolbar, status bar, filters sidebar and each of its
  sections, filter bar, details panel, tab bar, speed graph.
- Optional mode that shows the sidebar filters as combo boxes in the filter bar.
- Toolbar buttons can be shown or hidden from a right-click menu.
- A sensible default layout for a new installation.

## 3. Torrent behavior

- Optional defaults for "Download in sequential order" and "Download first and
  last pieces first", applied to every way of adding a torrent.
- "Add file" accepts `.torrent` files and also `.txt` or `.csv` lists of links.
- "Add link" accepts any link and sends it to the right downloader.

## 4. Build and delivery

- Compile-time switches for RSS, search, WebUI, plugins and media downloads.
  A build with all of them off must always compile and run.
- A one-click deploy script that replaces the installed copy (kept out of git).
- A professional README that describes the fork, without em dashes.

## 5. Media downloads (beyond torrents)

The main goal: one program for all downloads, not only torrents. yt-dlp came
first, then gallery-dl; more engines may follow.

### Layout

- Tabs: all downloads together, torrents, and one tab for each engine.
- One details area shared by all tabs, with the same size and look everywhere:
  general information, formats, files, preview and log.

### Adding links

- A link is routed to the engine that fits it. Gallery and file-hosting sites
  (for example Bunkr) go to gallery-dl; the user can add more sites.
- Each engine tab can add a link directly to that engine, and an existing
  download can be moved to the other engine.
- Information and available formats appear when adding, before downloading.
- Formats, quality or individual playlist and gallery items can be selected.
- Formats can be reloaded later, for example after adding cookies.
- Optional clipboard watching and drag and drop.

### Folders and files

- Unfinished files go to the torrent "incomplete" folder and finished files to
  the torrent "completed" folder, unless overridden.
- Each download has its own folder, and every file created there is listed and
  can be previewed and opened.
- Names are meaningful (video, album or gallery title).

### Progress and state

- Real continuous progress, speed, size, ETA and file counts, also when the add
  dialog is skipped.
- Status colors and icons, and added and completed dates.
- State survives a restart: finished stays finished, unfinished can resume.
- The details area updates while the selected download is running.
- Show what the engine reports: all offered formats and what was downloaded.

### Actions

- Start, force start, stop, restart, remove (same confirmation as torrents, with
  the option to delete files), rename, set location, copy, preview, open folder.
- Delete and Shift+Delete, the other shortcuts and the toolbar act on the active
  tab.
- Columns similar to the torrent list, shown or hidden from the header menu.

### Queue

- A global limit of simultaneous downloads, a limit for each engine, and a limit
  for each site inside an engine. Engine limits are on that engine's page.
- A queue position column and move up or down buttons, like the torrent queue. Finished items show `*` instead of a position.

### Retry and resume

- Incomplete or failed files are retried automatically and on request.
- Partial files continue where they stopped instead of starting again.

### Safety

- Removing files never deletes anything outside the download's own folder.
- Closing the program while downloads are running is safe and keeps their state.

### Settings and engines

- All engine settings are in the normal Options dialog, with many of the useful
  engine options (quality, subtitles, embedding, file names, extra arguments).
- Show each engine version, and offer to update or install it.

### Cookies

- Capture or import browser cookies, save them for later use, and reach this from
  the toolbar on media tabs and from the add dialog.
- If the browser is running, ask before closing it, then start it again and
  restore its tabs.

## 6. Duplicates

- Adding a link that already exists asks whether to resume it, add it again or
  cancel. Small differences in a link (tracking parameters, short forms) count as
  the same link.
- In batches and playlists, duplicates are skipped and reported.

## 7. Notifications

- Completed and failed downloads are notified, for torrents and media alike.
- A duplicate is reported as a duplicate, not as a generic error.

## 8. Past problems (regression checks)

- The browser started again by the cookie tool kept qBittorrent's network port,
  so torrents showed "offline" and stopped downloading.
- Progress jumped from 0 to 100 with nothing in between.
- gallery-dl showed no progress and a wrong name.
- gallery-dl sometimes left some files undownloaded.
- The details area did not update until another item was selected.
- Several albums from one site downloaded at once despite the limits wanted.
- Files and preview tabs were empty after a finished download.
- Gallery links were sent to yt-dlp.
- Rows in the media tables were too thin.
- The top edge of the window could not be used to resize it.

## 9. State of verification

The owner was still testing media downloads when this was written. Do not treat
any item in sections 5 to 7 as accepted only because code exists for it.

## 10. Ideas not requested yet

These appeared in planning only. Ask the owner before building any of them:
subscriptions, scheduler, aria2c, downloading parts of a video, live streams,
transcoding, browser extension or WebUI support, per-site presets, spotDL,
search, and a VPN or public IP indicator.

## 11. Requests from an older fork (confirm before using)

An earlier fork had these. They were not requested again for this one:
default save folders under `Downloads/torrents`, separate "full" and "minimal" editions, and removal of extra color themes.
