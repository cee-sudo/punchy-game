// SPDX-License-Identifier: GPL-3.0-only
// New versions of the launcher and the game, together, as one package from the project's GitHub page. The fetching and the replacing are
// Velopack's (https://velopack.io, MIT: Velopack.dll here and its Update.exe beside the program); here is only when to ask and what to show.
// Nothing is sent but the question. A folder that Velopack did not make (built by hand) never asks.
// (the checks: SOLO_UPDATE_TEST=http://127.0.0.1:PORT/ asks a server on this PC instead)
using System;
using System.Net;
using Velopack;
using Velopack.Sources;

class Update {
    const string Page = "https://github.com/cee-sudo/punchy-game";
    readonly UpdateManager from;
    readonly UpdateInfo what;
    public string Version { get { string v = what.TargetFullRelease.Version.ToString(); return v.EndsWith(".0") ? v.Substring(0, v.Length - 2) : v; } }
    public double Large { get { return what.TargetFullRelease.Size / 1e6; } } // (megabytes)
    Update(UpdateManager from, UpdateInfo what) { this.from = from; this.what = what; }

    static IUpdateSource Source() {
        Uri to;
        string at = Environment.GetEnvironmentVariable("SOLO_UPDATE_TEST");
        if (at != null && Uri.TryCreate(at, UriKind.Absolute, out to) && to.Scheme == "http" && to.Host == "127.0.0.1") return new SimpleWebSource(at);
        return new GithubSource(Page, null, false);
    }
    // The first thing the program does: Velopack starts it for its own steps too
    public static void Begin() { VelopackApp.Build().Run(); }
    public const string Newest = "newest", NoAnswer = "no answer", ByHand = "by hand", Found = "found";
    // A newer version, or null; and why
    public static Update Look(out string why) {
        try {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12; // (not on by itself in older Windows 10)
            var from = new UpdateManager(Source());
            if (!from.IsInstalled) { why = ByHand; return null; }
            var what = from.CheckForUpdates();
            why = what == null ? Newest : Found;
            return what == null ? null : new Update(from, what);
        } catch (Exception) { // (an update is never a reason not to play)
            why = NoAnswer;
            return null;
        }
    }
    public void Fetch(Action<int> percent) { from.DownloadUpdates(what, percent); } // (checked against its checksum)
    public void Restart() { from.ApplyUpdatesAndRestart(what.TargetFullRelease); } // (does not come back)
}
