// SPDX-License-Identifier: GPL-3.0-only
// Is there a newer version on the project's GitHub page? Nothing is sent but the question. The launcher then shows a green arrow that opens the
// download in the browser. (One that fetches it and puts it in place by itself is written and works: branch self-update. Not shipped: Windows
// Defender takes a program that does that and is not signed for a trojan, 2026-12-26. First sign it.)
// (the checks: SOLO_UPDATE_TEST=http://127.0.0.1:PORT/... asks a server on this PC instead)
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Web.Script.Serialization;

class Update {
    const string Page = "cee-sudo/punchy-game";
    static readonly string Test = Loopback(Environment.GetEnvironmentVariable("SOLO_UPDATE_TEST"));
    static string Loopback(string at) {
        Uri to;
        return at != null && Uri.TryCreate(at, UriKind.Absolute, out to) && to.Scheme == "http" && to.Host == "127.0.0.1" ? at : null;
    }

    public string Version, Address;

    static HttpWebRequest Ask(string address) {
        ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; // (TLS 1.2: not on by itself in older Windows 10)
        var ask = (HttpWebRequest)WebRequest.Create(address);
        ask.UserAgent = "ThirdStrikeLauncher";
        ask.Timeout = ask.ReadWriteTimeout = 15000;
        return ask;
    }
    // A newer version than `mine`, or null (also when there is no network, or the page is not there)
    public static Update Look(string mine) {
        try {
            string said;
            var ask = Ask(Test ?? "https://api.github.com/repos/" + Page + "/releases/latest");
            using (var answer = ask.GetResponse()) using (var text = new StreamReader(answer.GetResponseStream())) said = text.ReadToEnd();
            var all = (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = 4 << 20 }.DeserializeObject(said);
            string version = ((string)all["tag_name"]).TrimStart('v');
            if (new Version(version) <= new Version(mine)) return null;
            foreach (Dictionary<string, object> one in (IEnumerable)all["assets"]) {
                if ((string)one["name"] != "Launcher.zip") continue;
                var found = new Update { Version = version, Address = (string)one["browser_download_url"] };
                return Test != null || found.Address.StartsWith("https://github.com/" + Page + "/releases/download/", StringComparison.Ordinal) ? found : null;
            }
        } catch (Exception) { // (an update is never a reason not to play)
        }
        return null;
    }
}
