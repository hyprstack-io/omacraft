#pragma once

#include <QString>

// omabar16 became omacraft.bar, like every other OmaCraft component. This
// moves a user across once: shell.json's bar id, the bar's data folder (an
// omabar16 link is left behind for anything still reading the old place) and
// the old plugin (a link is dropped, a folder stashed), and omacraft.bar is
// linked to barSource in its place. Each file it rewrites is backed up first.
namespace BarMigration {
// Returns true when it changed something; running it again changes nothing.
// barSource: omacraft.bar's code. Without it nothing changes, so the bar
// never points at a plugin that isn't there.
bool run(const QString &home, const QString &barSource);
}
