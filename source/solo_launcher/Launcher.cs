// SPDX-License-Identifier: GPL-3.0-only
// The launcher of Third Strike: Solo Edition, a Windows 98 window drawn dot by dot (View.cs). Where the game's program is: games.ini.
// The news and its pictures are in the look folder beside it (news.txt; logo98.png, icon16.png, globe.txt: made by look98.py).
// Built by tools/sf3.py with the C# compiler that is part of Windows (C# 5).
// (the checks: Launcher.exe --shot FILE.png [solo|news|newsend|newest|update|updatepage|updating|ask|failed|play|sounds|click:X,Y;X,Y>X,Y] [MILLISECONDS]: a picture
// of the window, never on the screen; play: the game is started too, and stopped after the picture. Nothing moves in it: SOLO_AT="open 0.3" (or turn,
// box, blink) shows that movement so many seconds in)
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using IOPath = System.IO.Path;

[assembly: System.Reflection.AssemblyTitle("Third Strike")] // (the name Windows shows; the file stays "Third Strike.exe", so pinned shortcuts keep working)
[assembly: System.Reflection.AssemblyProduct("Third Strike")]

// An ini file, changed a key at a time: everything else in it stays as it is
class Ini {
    readonly string path;
    readonly List<string> lines = new List<string>();
    public Ini(string path) {
        this.path = path;
        if (File.Exists(path)) lines.AddRange(File.ReadAllLines(path));
    }
    int Find(string section, string key, out int end) {
        int at = lines.FindIndex(l => l.Trim() == "[" + section + "]");
        end = -1;
        if (at < 0) return -1;
        end = at + 1;
        for (int i = at + 1; i < lines.Count && !lines[i].TrimStart().StartsWith("["); i++) {
            if (lines[i].Trim() != "") end = i + 1;
            int equals = lines[i].IndexOf('=');
            if (equals > 0 && lines[i].Substring(0, equals).Trim() == key) return i;
        }
        return -1;
    }
    public string Get(string section, string key) { // (null: not there)
        int end, at = Find(section, key, out end);
        return at < 0 ? null : lines[at].Substring(lines[at].IndexOf('=') + 1).Trim();
    }
    public void Set(string section, string key, string value) {
        int end, at = Find(section, key, out end);
        string line = key + "=" + value;
        if (at >= 0) lines[at] = line;
        else if (end >= 0) lines.Insert(end, line);
        else { lines.Add("[" + section + "]"); lines.Add(line); }
        Directory.CreateDirectory(IOPath.GetDirectoryName(path));
        File.WriteAllLines(path, lines, new UTF8Encoding(false));
    }
}

// The game: where its program is and where it keeps its own things
class Game {
    public string Program, Home, OldName;
    public string Settings { get { return IOPath.Combine(Home, "settings.ini"); } }
    Ini Kept() { return new Ini(Settings); }
    const string KeptIn = "solo"; // (the launcher's own choices: a part of the game's settings, whose Options change the full screen too)

    public string File {
        get {
            var old = new Ini(IOPath.Combine(Launcher.Data, "launcher.ini"));
            string fightcade = IOPath.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), @"Fightcade\emulator\fbneo\ROMs\sfiii3nr1.zip");
            foreach (string at in new[] { Kept().Get(KeptIn, "rom"), old.Get("game." + OldName, "rom"), old.Get("game.sfiii3", "rom"), fightcade })
                if (!string.IsNullOrEmpty(at) && System.IO.File.Exists(at)) return at;
            return null;
        }
        set { Kept().Set(KeptIn, "rom", value); }
    }
    public bool Full {
        get { return (Kept().Get(KeptIn, "fullscreen") ?? new Ini(IOPath.Combine(Launcher.Data, "launcher.ini")).Get("video", "fullscreen")) == "1"; }
    }
    static string Quoted(string one) { return "\"" + one + "\""; }
    // The fighters' portraits, made once from the player's own game file (the download has none of the game's art)
    string Portraits { get { return IOPath.Combine(Home, "solo_fighters.bin"); } }
// (and the stages' pictures and the 3D stage: the game writes solo_made.txt last of all, a copy of the version's parts\made.txt. Another one there,
    // or none, after an update from before 0.5.1 too: made again)
    public bool Ready {
        get {
            string made = IOPath.Combine(Parts, "made.txt"), done = IOPath.Combine(Home, "solo_made.txt");
            if (!System.IO.File.Exists(made)) return System.IO.File.Exists(Portraits) || System.IO.File.Exists(IOPath.Combine(IOPath.GetDirectoryName(Program), "solo_fighters.bin"));
            try { return System.IO.File.Exists(Portraits) && System.IO.File.Exists(done) && System.IO.File.ReadAllText(done) == System.IO.File.ReadAllText(made); } catch (IOException) { return false; }
        }
    }
    // What the game's menus take from beside its settings and a version brings with it (game\parts: sounds, pictures). An update replaces the
    // program's folder only, never the settings': so what is missing or another one there is put there before the game starts
    string Parts { get { return IOPath.Combine(IOPath.GetDirectoryName(Program), "parts"); } }
    public void Bring() {
        if (!Directory.Exists(Parts)) return;
        Directory.CreateDirectory(Home);
        foreach (string from in Directory.GetFiles(Parts)) {
            string to = IOPath.Combine(Home, IOPath.GetFileName(from));
            var a = new FileInfo(from);
            var b = new FileInfo(to);
            if (b.Exists && a.Length == b.Length && a.LastWriteTimeUtc == b.LastWriteTimeUtc) continue;
            System.IO.File.Copy(from, to + ".part", true); // (whole or not at all)
            System.IO.File.SetLastWriteTimeUtc(to + ".part", a.LastWriteTimeUtc);
            if (b.Exists) System.IO.File.Delete(to);
            System.IO.File.Move(to + ".part", to);
        }
    }
    public Process Prepare() {
        Directory.CreateDirectory(Home);
        return Run("--rom " + Quoted(File) + " --make-portraits " + Quoted(Portraits));
    }
    public Process Start() {
        Directory.CreateDirectory(IOPath.Combine(Home, "saves"));
        string words = "--rom " + Quoted(File) + " --eeprom " + Quoted(IOPath.Combine(Home, "saves", "eeprom.bin")) + " --settings " + Quoted(Settings) +
                       (Full ? " --fullscreen" : "") + " --features widescreen";
        return Run(words);
    }
    Process Run(string words) {
        Directory.CreateDirectory(IOPath.Combine(Home, "logs"));
        var start = new ProcessStartInfo(Program, words) { UseShellExecute = false, WorkingDirectory = IOPath.GetDirectoryName(Program), RedirectStandardError = true, RedirectStandardOutput = true, CreateNoWindow = true };
        start.EnvironmentVariables["RECOMP_LAUNCHER_INI"] = IOPath.Combine(Launcher.Data, "launcher.ini"); // (where the controllers' own layouts are looked for)
        // (closed when the game has said its last on both ways out; a log that can't be written never stops a game)
        TextWriter log = TextWriter.Null;
        try {
            log = new StreamWriter(new FileStream(IOPath.Combine(Home, "logs", "game.log"), FileMode.Create, FileAccess.Write, FileShare.ReadWrite | FileShare.Delete)) { AutoFlush = true };
        } catch (IOException) {
        } catch (UnauthorizedAccessException) {
        }
        int open = 2;
        LastLine = null;
        var process = new Process { StartInfo = start, EnableRaisingEvents = true };
        DataReceivedEventHandler keep = (s, e) => { lock (start) {
            if (e.Data == null) { if (--open == 0) log.Dispose(); return; }
            if (open > 0) log.WriteLine(e.Data);
            LastLine = e.Data;
        } };
        process.OutputDataReceived += keep;
        process.ErrorDataReceived += keep;
        try { process.Start(); } catch { log.Dispose(); throw; }
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        return process;
    }
    public string LastLine;
}

class Launcher {
    public static readonly string Here = AppDomain.CurrentDomain.BaseDirectory;
    // (a test copy, with a folder "Test data" beside its Third Strike.exe, keeps everything there: apart from the copy that is played)
    static readonly string Test = IOPath.GetFullPath(IOPath.Combine(Here, @"..\Test data"));
    public static readonly string Data = Environment.GetEnvironmentVariable("SOLO_HOME") ?? (Directory.Exists(Test) ? Test : null) ?? IOPath.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "SF3comp");
    const int W = 840, H = 594, Paper = 0xEEEAE0, Ink = 0x121214, Hot = 0xFF6A00, Grey = 0x7C7A75, Soft = 0xCECABE, Green = 0x007A1E;

    Window window;
    Game game;
    Process running;
    bool still;
    readonly Picture on = new Picture(W, H);
    WriteableBitmap shown;
    Image image;
    Picture logo, sign;
    Globe globe;
    readonly Picture half = new Picture(134, 93); // (the globe's corner)
    // (Windows' own, Old.cs: the download's moving picture, with Explorer's "e" where its globe was. The planet in the window's corner stays ours: the user, 2026-12-30)
    readonly List<Picture> papers = Old.Download();
    double spin = 30;

    [STAThread]
    static void Main(string[] args) {
        Update.Begin();
        bool first;
        using (var one = new Mutex(true, "ThirdStrikeLauncher " + Process.GetCurrentProcess().ProcessName, out first)) {
            bool shot = args.Length > 1 && args[0] == "--shot";
            if (!first && !shot) { // (already open: that one comes to the front)
                foreach (Process other in Process.GetProcessesByName(Process.GetCurrentProcess().ProcessName))
                    if (other.MainWindowHandle != IntPtr.Zero) { ShowWindow(other.MainWindowHandle, 9); SetForegroundWindow(other.MainWindowHandle); }
                return;
            }
            try {
                new Launcher().Run(shot ? args : null);
            } catch (Exception error) {
                if (shot) { Console.Error.WriteLine(error); Environment.ExitCode = 1; return; }
                MessageBox.Show("The launcher could not start.\n\n" + error.Message, "Third Strike");
            }
        }
    }

    void Run(string[] shot) {
        var app = new Application();
        var places = new Ini(IOPath.Combine(Here, "games.ini"));
        game = new Game { OldName = "sfiii3dev", Program = Full(places.Get("solo", "program")), Home = IOPath.Combine(Data, "Games", places.Get("solo", "home") ?? "Street Fighter III 3rd Strike Solo Test") };
        logo = Picture.From(IOPath.Combine(Here, "look", "logo98.png"));
        sign = Picture.From(IOPath.Combine(Here, "look", "icon16.png"));
        globe = new Globe(IOPath.Combine(Here, "look", "globe.txt"));
        ReadNews();
        Sounds.Silent = still = shot != null;

        // (never stretched by a part: that was blurred. These are the sizes the user liked (the first design's, half as large again), made whole: the old
        // font's own letters 20, 24 and 37 high, everything else of dots two by two; on a very large screen all of it twice; the user, 2026-12-29)
        double dots = 1;
        using (var screen = System.Drawing.Graphics.FromHwnd(IntPtr.Zero)) dots = screen.DpiX / 96.0;
        Rect room = SystemParameters.WorkArea;
        times = Math.Max(1, (int)(Math.Min(room.Width * dots / W, room.Height * dots / H) * 0.65));
        shown = new WriteableBitmap(W * times, H * times, 96, 96, PixelFormats.Bgr32, null);
        large = new int[shown.PixelWidth * shown.PixelHeight];
        image = new Image { Source = shown, Stretch = Stretch.Fill, Width = shown.PixelWidth / dots, Height = shown.PixelHeight / dots, SnapsToDevicePixels = true };
        RenderOptions.SetBitmapScalingMode(image, BitmapScalingMode.NearestNeighbor);
        window = new Window { Title = "Third Strike", WindowStyle = WindowStyle.None, ResizeMode = ResizeMode.CanMinimize, UseLayoutRounding = true, Content = image, Width = image.Width, Height = image.Height,
                              WindowStartupLocation = WindowStartupLocation.CenterScreen, Background = Brushes.Silver };
        Pointers.Make(times);
        Point();
        string icon = IOPath.Combine(Here, "look", "icon.ico");
        if (File.Exists(icon)) window.Icon = BitmapFrame.Create(new Uri(icon), BitmapCreateOptions.None, BitmapCacheOption.OnLoad);

        image.MouseLeftButtonDown += (s, e) => { At(e.GetPosition(image)); if (Press()) image.CaptureMouse(); else if (my < 34 && e.ButtonState == MouseButtonState.Pressed) window.DragMove(); };
        image.MouseMove += (s, e) => { At(e.GetPosition(image)); Move(); };
        image.MouseLeftButtonUp += (s, e) => { At(e.GetPosition(image)); LetGo(); image.ReleaseMouseCapture(); };
        image.MouseLeave += (s, e) => { if (held == null) { mx = my = -1; Over(); } };
        image.MouseWheel += (s, e) => { if (page == 1 && !Asking) Scroll(top - Math.Sign(e.Delta) * 3); };
        window.PreviewKeyDown += Key;
        window.Activated += (s, e) => { live = true; Sounds.Awake(running == null); ReadNews(); Draw(); }; // (an update put in place meanwhile)
        window.Deactivated += (s, e) => { live = still; Sounds.Awake(false); Draw(); };
        window.SourceInitialized += (s, e) => Corners();
        Pads();
        if (still) SetUpShot(app, shot);
        LookForUpdate();
        // (the globe turns, once round in two minutes; not while a game runs or the window is put away)
        window.ContentRendered += (s, e) => { if (opened > life.Elapsed.TotalSeconds) { opened = life.Elapsed.TotalSeconds; Sounds.Play(Sounds.Open); Animate(); } };
        var clock = Stopwatch.StartNew();
        var turn = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(66) };
        turn.Tick += (s, e) => { double gone = clock.Elapsed.TotalSeconds; clock.Restart(); if (still || moving != null || running != null || window.WindowState == WindowState.Minimized) return; spin = (spin + 3 * Math.Min(gone, 0.2)) % 360; Draw(true); };
        turn.Start();
        Draw();
        app.Run(window);
    }
    static string Full(string path) { return IOPath.GetFullPath(IOPath.Combine(Here, path ?? "")); }

    // ---- What it shows ----
    string version = "?", newsText;
    class Line { public char Kind; public string Words; } // (Kind: * a point begins, o one that isn't finished, # a heading, or a blank: the line before goes on)
    List<Line> news = new List<Line>(); // (cut to the box's width)
    void ReadNews() {
        string all = File.ReadAllText(IOPath.Combine(Here, "look", "news.txt"));
        if (all == newsText) return;
        newsText = all;
        var lines = all.Replace("\r", "").Split('\n').Where(l => l.Trim() != "").ToArray();
        version = lines.Length > 0 ? lines[0].Trim() : "?";
        // (a line of news.txt is a point; "# WORDS" is a heading, and what comes under it isn't finished: its squares are empty.
        // All of it in the box if it fits, else narrower, beside a bar)
        foreach (int wide in new[] { 468, 444 }) {
            news.Clear();
            char kind = '*';
            foreach (string one in lines.Skip(1)) {
                if (one.StartsWith("#")) { kind = 'o'; if (news.Count > 0) news.Add(new Line { Kind = ' ', Words = "" }); news.Add(new Line { Kind = '#', Words = one.Substring(1).Trim() }); continue; }
                char begins = kind;
                foreach (string line in Picture.Lines(one.Trim(), wide)) { news.Add(new Line { Kind = begins, Words = line }); begins = ' '; }
            }
            if (news.Count <= Rows) break;
        }
        top = 0;
    }

    class Spot { public int X0, Y0, X1, Y1; public string Name; public Action Do; }
    readonly List<Spot> spots = new List<Spot>();
    int page, mx = -1, my = -1, top, grip = -1, gripTop; // (page: 0 Play, 1 What's New, 2 Update)
    string held, over;
    bool live = true;
    const int Rows = 12, Step = 22; // (the news box: its lines, and from one line to the next)
    int track = 1; // (how far its bar's grip can go)

    // ---- What moves (all of it short; presses count again when the opening has ended) ----
    readonly Stopwatch life = Stopwatch.StartNew();
    double opened = double.MaxValue, turned = -99, boxed = -99, blinked = -99, hovered = -99, played = -99, fetching = -99; // (when each began, in seconds)
    const double Opening = 0.95, Turning = 0.22, Boxing = 0.24, Blinking = 1.8, Hovering = 0.1, Starting = 1.2;
    int turnedFrom;
    int[] boxedFrom = { W / 2, H / 2, W / 2 + 40 };
    readonly string at = Environment.GetEnvironmentVariable("SOLO_AT") ?? ""; // (the checks)
    double Gone(string what, double since) {
        if (still) return at.StartsWith(what + " ") ? double.Parse(at.Substring(what.Length + 1), System.Globalization.CultureInfo.InvariantCulture) : 99;
        return Math.Max(0, life.Elapsed.TotalSeconds - since);
    }
    bool Opens { get { return Gone("open", opened) < Opening; } }
    // How far along, 0 to 1: quick at first, then settling
    static double Along(double gone, double from, double takes) { double k = Math.Max(0, Math.Min(1, (gone - from) / takes)); return 1 - (1 - k) * (1 - k) * (1 - k); }
    DispatcherTimer moving;
    void Animate() {
        if (still || moving != null) return;
        double last = life.Elapsed.TotalSeconds;
        moving = new DispatcherTimer(DispatcherPriority.Render) { Interval = TimeSpan.FromMilliseconds(16) };
        moving.Tick += (s, e) => {
            double now = life.Elapsed.TotalSeconds, step = Math.Min(0.1, now - last);
            last = now;
            // (the globe whirls as the launcher opens and as the game starts)
            double fast = Math.Max(1 - Gone("open", opened) / Opening, now - played < Starting ? (now - played) / Starting : 0);
            spin = (spin + (3 + 400 * Math.Max(0, fast)) * step) % 360;
            if (!updating && !Opens && now - turned > Turning && now - boxed > Boxing && now - blinked > Blinking && now - hovered > Hovering && now - played > Starting) { moving.Stop(); moving = null; }
            Draw();
        };
        moving.Start();
    }
    // A click, a moment of the hourglass, then it is done (as on a computer of 1998; the user)
    bool shortly;
    void Shortly(Action what) {
        if (shortly) return;
        shortly = true;
        Sounds.Play(Sounds.Click);
        Point();
        var wait = new DispatcherTimer { Interval = TimeSpan.FromSeconds(0.45) };
        wait.Tick += (s, e) => { wait.Stop(); shortly = false; Point(); what(); };
        wait.Start();
    }
    void Point() {
        bool link = over != null && (over.StartsWith("row") || over == "available") && !Asking;
        var now = shortly || updating || running != null || Asking && saidDo == waits ? Pointers.Wait : link ? Pointers.Hand : Pointers.Arrow;
        if (window.Cursor != now) window.Cursor = now;
    }

    void At(Point p) { mx = (int)(p.X * W / image.ActualWidth); my = (int)(p.Y * H / image.ActualHeight); }
    Spot Under() { return spots.LastOrDefault(s => mx >= s.X0 && mx <= s.X1 && my >= s.Y0 && my <= s.Y1); }
    void Over() { var one = Under(); string name = one == null ? null : one.Name; if (name != over || held != null) { if (name != over) { hovered = life.Elapsed.TotalSeconds; Animate(); } over = name; Draw(); } }
    void Move() { if (grip >= 0) Scroll(gripTop + (int)Math.Round((my - grip) * (double)news.Count / track)); else Over(); }
    bool Press() { // (false: on nothing)
        if (shortly) return true;
        Over();
        var one = Under();
        if (one == null) {
            if (Asking && saidDo != waits) Sounds.Play(Sounds.Ding); // (as Windows does when another window waits for an answer)
            return false;
        }
        if (one.Name == "grip") { grip = my; gripTop = top; return true; }
        held = one.Name;
        Draw();
        return true;
    }
    void LetGo() {
        string was = held;
        grip = -1;
        held = null;
        var now = Under();
        Draw();
        if (was == null || now == null || now.Name != was) return;
        pressed = now;
        if (was != "shut" && was != "play" && was != "min" && was != "above" && was != "below") Sounds.Play(Sounds.Click);
        now.Do();
        pressed = null;
    }
    Spot pressed; // (a window in the window comes out of what was pressed)
    bool Down(string name) { return held == name && over == name; }
    void Add(string name, int x0, int y0, int x1, int y1, Action what) { spots.Add(new Spot { Name = name, X0 = x0, Y0 = y0, X1 = x1, Y1 = y1, Do = what }); }
    void Button(string name, int x0, int y0, int x1, int y1, string says, bool main, bool enabled, Action what, int under = -1) {
        on.Button(x0, y0, x1, y1, says, main, Down(name), enabled, under);
        if (enabled) Add(name, x0, y0, x1, y1, what);
    }
    void Scroll(int to) { to = Math.Max(0, Math.Min(news.Count - Rows, to)); if (to != top) { top = to; Draw(); } }
    void Turn(int to) {
        if (to != page) { turnedFrom = page; turned = life.Elapsed.TotalSeconds; Animate(); }
        page = to; 
        if (to == 2 && update == null && !still) LookOnce();
        Draw();
    }

    void Draw(bool globeOnly = false) {
        if (shown == null) return;
        spots.Clear();
        on.Within();
        on.Window(0, 0, W - 1, H - 1);
        on.Bar(6, 6, W - 7, "Welcome to Third Strike: Solo Edition", live ? Ink : Picture.Dark, live ? Hot : 0xB5B5B5);
        on.Stamp(sign, 8, 7);
        Glyph("shut", W - 33, 9, () => Shortly(Leave));
        Glyph("min", W - 60, 9, () => window.WindowState = WindowState.Minimized);
        const int X = 6, Y = 33, R = W - 7, B = H - 7, Side = X + 255, Page = X + 300;
        on.Fill(X, Y, R, B, Paper);
        on.Within(X, Y, R, B);
        double t = Gone("open", opened), u = Gone("turn", turned);
        Func<double, double, double, int> aside = (from, takes, far) => (int)Math.Round((1 - Along(t, from, takes)) * -far); // (still so far to the left)
        for (int i = 0; i < half.Dots.Length; i++) half.Dots[i] = -1;
        globe.Draw(half, 96, 97 + (int)Math.Round(143 * (1 - Along(t, 0.1, 0.7))), 95, spin, Soft, 0xE2DED3, 0x969288);
        on.Stamp(half, 566, 402, 2);
        on.Stamp(logo, X + 27 + aside(0, 0.35, 700), Y + 24, 2);
        on.Fill(X, Y + 114, X + (int)((R - X) * Along(t, 0.15, 0.4)), Y + 117, Ink);
        on.Fill(X, Y + 114, X + (int)((Side - X) * Along(t, 0.15, 0.2)), Y + 117, Hot);
        int off = aside(0.25, 0.25, 270);
        on.Fill(X, Y + 146, Side + off, Y + 171, Ink);
        on.Text(X + 27 + off, Y + 149, "C O N T E N T S", Paper, 20, true);
        string[] names = { "Play", "What's New", "Update" };
        int[] marks = { Ink, 0x5A5955, 0xA2A098 }; // (lighter row by row: the user)
        for (int i = 0; i < names.Length; i++) {
            int y = Y + 182 + i * 45, which = i;
            string name = "row" + i;
            off = aside(0.32 + i * 0.08, 0.25, 270);
            if (over == name) on.Fill(X, y, X + (int)((Side - X) * Along(Gone("hover", hovered), 0, Hovering)), y + 38, 0xE0DBCD);
            on.Fill(X + 9, y + 37, Side + off, y + 38, Soft);
            Add(name, X, y, Side, y + 38, () => Turn(which)); // (only the button starts the game: the user)
        }
        // (the orange bar runs from the page before to this one, under the words)
        int bar = Y + 182 + (int)Math.Round(45 * (turnedFrom + (page - turnedFrom) * Along(u, 0, Turning)));
        on.Fill(X, bar, Side + aside(0.32 + page * 0.08, 0.25, 270), bar + 38, Hot);
        for (int i = 0; i < names.Length; i++) on.Fill(X, Y + 182 + i * 45, X + 8 + aside(0.32 + i * 0.08, 0.25, 270), Y + 220 + i * 45, marks[i]); // (seen on the orange too: the user)
        for (int i = 0; i < names.Length; i++) on.Text(X + 27 + aside(0.32 + i * 0.08, 0.25, 270), Y + 190 + i * 45, names[i], Ink, 24, true);
        // (a page is uncovered from the left)
        on.Within(X, Y, Page - 10 + (int)((R - Page + 10) * Math.Min(Along(t, 0.55, 0.35), Along(u, 0, Turning))), B);
        if (page == 0) {
            on.Text(Page, Y + 144, "Welcome", Ink, 37);
            int y = Y + 200;
            foreach (string l in new[] { "Thanks for checking out Solo Edition!", "", "If you run across any bugs or have suggestions, feel free to", "let me know in the YouTube comments section. I make sure to", "check whenever I can." }) { on.Text(Page, y, l, Ink); y += l == "" ? 11 : Step; }
        }
        if (page == 1) News(Page, Y + 144);
        if (page == 2) Updates(Page, Y + 144);

        on.Within(X, Y, R, B);
        string says = "Version " + version + ".";
        on.Text(X + 27, B - 34, says, Grey);
        int after = X + 27 + Picture.Wide(says + " ");
        if (Newer != null) {
            double b = Gone("blink", blinked);
            if (b > Blinking || (int)(b / 0.3) % 2 == 1) on.Text(after, B - 34, "Update available", Green, Picture.Body, true);
            Add("available", after, B - 36, after + Picture.Wide("Update available", Picture.Body, true), B - 13, () => Turn(2));
        } else if (looked == Update.Newest || looked == Update.ByHand) on.Text(after, B - 34, "You have the newest update.", Grey);

        if (page == 2) { if (!updating) Button("get", 677, 532, 811, 568, "Update", true, running == null && (Newer != null || looked == Update.NoAnswer), Renew, 0); } // (grey: nothing newer. No answer: it asks again)
        else Button("play", 677, 532, 811, 568, running == null ? "Play" : preparing ? "Getting ready" : "Playing", true, running == null, () => Shortly(Play), 0);
        if (updating) { spots.Clear(); Fetching(); }
        if (Asking) { spots.Clear(); Box(); }
        if (Opens) spots.Clear();
        on.Within();
        Point();
        if (globeOnly) Show(566, 402, R, B); else Show(0, 0, W - 1, H - 1);
    }
    // The picture on the screen: each dot so many of the screen's
    int times = 1;
    int[] large;
    void Show(int x0, int y0, int x1, int y1) {
        int n = times, w = shown.PixelWidth, a = x0 * n, b = y0 * n, c = (x1 + 1) * n, d = (y1 + 1) * n;
        for (int y = b; y < d; y++) for (int x = a, from = y / n * W; x < c; x++) large[y * w + x] = on.Dots[from + x / n];
        shown.WritePixels(new Int32Rect(a, b, c - a, d - b), large, w * 4, a, b);
    }
    void Glyph(string kind, int x, int y, Action what) {
        bool down = Down(kind);
        on.Button(x, y, x + 23, y + 20, "", false, down);
        int d = down ? 2 : 0;
        x += d; y += d;
        if (kind == "min") on.Fill(x + 6, y + 13, x + 13, y + 14, 0);
        else for (int i = 0; i < 5; i++) { on.Fill(x + 6 + 2 * i, y + 5 + 2 * i, x + 9 + 2 * i, y + 6 + 2 * i, 0); on.Fill(x + 14 - 2 * i, y + 5 + 2 * i, x + 17 - 2 * i, y + 6 + 2 * i, 0); }
        Add(kind, x - d, y - d, x + 23, y + 20, what);
    }
    void News(int x, int y) {
        on.Text(x, y, "What's New", Ink, 37);
        string says = "Version " + version;
        on.Text(811 - Picture.Wide(says), y + 17, says, Grey);
        int y0 = y + 50, y1 = y0 + 6 + Rows * Step + 6, x1 = 811;
        on.Field(x, y0, x1, y1, Picture.White);
        for (int i = 0; i < Rows && top + i < news.Count; i++) {
            var line = news[top + i];
            int v = y0 + 6 + i * Step;
            if (line.Kind == '#') { on.Text(x + 11, v, line.Words, Ink, Picture.Body, true); on.Fill(x + 11, v + 20, x + 11 + Picture.Wide(line.Words, Picture.Body, true), v + 21, Hot); continue; }
            if (line.Kind != ' ') on.Fill(x + 11, v + 7, x + 18, v + 14, Hot);
            if (line.Kind == 'o') on.Fill(x + 13, v + 9, x + 16, v + 12, Picture.White);
            on.Text(x + 27, v, line.Words, Ink);
        }
        if (news.Count <= Rows) return;
        int bx = x1 - 27, b0 = y0 + 4, b1 = y1 - 4; // (the bar: two buttons, and a grip as long as what is in sight)
        on.Fill(bx, b0, bx + 23, b1, Picture.Light);
        on.Button(bx, b0, bx + 23, b0 + 23, "", false, Down("up"));
        on.Button(bx, b1 - 23, bx + 23, b1, "", false, Down("down"));
        for (int i = 0; i < 4; i++) { on.Fill(bx + 11 - 2 * i, b0 + 8 + 2 * i, bx + 12 + 2 * i, b0 + 9 + 2 * i, 0); on.Fill(bx + 11 - 2 * i, b1 - 9 - 2 * i, bx + 12 + 2 * i, b1 - 8 - 2 * i, 0); }
        int room = track = b1 - b0 - 47, g0 = b0 + 24 + room * top / news.Count, g1 = g0 + room * Rows / news.Count;
        Add("above", bx, b0 + 24, bx + 23, g0, () => Scroll(top - Rows + 1));
        Add("below", bx, g1, bx + 23, b1 - 24, () => Scroll(top + Rows - 1));
        on.Button(bx, g0, bx + 23, g1);
        Add("grip", bx, g0, bx + 23, g1, () => { });
        Add("up", bx, b0, bx + 23, b0 + 23, () => Scroll(top - 1));
        Add("down", bx, b1 - 23, bx + 23, b1, () => Scroll(top + 1));
    }
    void Updates(int x, int y) {
        on.Text(x, y, "Update", Ink, 37);
        string says = Newer != null ? "Version " + Newer + " is available!\nYou have version " + version + ".\n\nPress the Update button. The launcher closes, then opens again by itself when it's done."
            : looked == Update.Newest || looked == Update.ByHand ? "Nothing available right now."
            : looked == Update.NoAnswer ? "Couldn't look for a new version.\nCheck your internet connection."
            : "Looking for a new version...";
        int v = y + 56;
        foreach (string l in Picture.Lines(says, 480)) { on.Text(x, v, l, Ink); v += l == "" ? 11 : Step; }
    }

    // An update on its way, as Windows 98 showed a download: the globe, a folder, and sheets of paper flying from one to the other
    static readonly string[] sheet = { "########.", "#oooooo##", "#oooooo####", "#ooooooooo#", "#o######oo#", "#ooooooooo#", "#o#######o#", "#ooooooooo#", "#o#####ooo#", "#ooooooooo#", "#o#######o#", "#ooooooooo#", "###########" };
    static readonly string[] folder = {
        "  ######", " #yyyyyy#", "#yyyyyyyy###########", "#yyyyyyyyyyyyyyyyyyy#", "#ooooooooooooooooooo#", "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#",
        "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#", "#oyyyyyyyyyyyyyyyyyd#", "#oddddddddddddddddd#", "####################" };
    void Sign(string[] rows, int x, int y) {
        for (int v = 0; v < rows.Length; v++) for (int u = 0; u < rows[v].Length; u++) {
            int c = "#oyd".IndexOf(rows[v][u]);
            if (c >= 0) on.Fill(x + u * 2, y + v * 2, x + u * 2 + 1, y + v * 2 + 1, new[] { Ink, Picture.White, 0xFFB066, 0xC86400 }[c]);
        }
    }
    readonly Picture little = new Picture(38, 38);
    void Fetching() {
        const int wide = 480, high = 252;
        int x = (W - wide) / 2, y = (H - high) / 2;
        bool whole = percent >= 100;
        on.Within();
        on.Window(x, y, x + wide - 1, y + high - 1);
        on.Bar(x + 6, y + 6, x + wide - 7, whole ? "Putting it in place" : percent + "% of version " + Newer + " done", Ink, Hot);
        if (papers == null) {
        for (int i = 0; i < little.Dots.Length; i++) little.Dots[i] = -1;
        globe.Draw(little, 18, 18, 18, spin * 8, 0x9A978F, 0xAFADA8, Ink);
        on.Stamp(little, x + 34, y + 52, 2);
        Sign(folder, x + wide - 34 - 42, y + 74);
        // (three on the way, each a second and a half; behind the folder's front they are gone)
        double t = Gone("fetch", fetching);
        if (still && t > 90) t = 0.5;
        if (!whole) for (int i = 0; i < 3; i++) {
            double k = (t / 1.5 + i / 3.0) % 1;
            if (t / 1.5 + i / 3.0 < 1 && i > 0 && !still) continue; // (one after another at first)
            Sign(sheet, (int)Math.Round((x + 100 + k * 266) / 2) * 2, (int)Math.Round((y + 76 - 34 * Math.Sin(k * Math.PI)) / 2) * 2);
        }
        } else {
            double s = still ? 1.2 : Gone("fetch", fetching);
            on.Stamp(papers[whole ? papers.Count - 1 : (int)(s * 10) % papers.Count], x + (wide - papers[0].W) / 2, y + 56, 1);
        }
        double all = update == null ? 0 : update.Large;
        on.Text(x + 30, y + 134, whole ? "The launcher opens again in a moment." : all < 0.1 ? "Getting version " + Newer + "..."
            : "Getting it: " + (all * percent / 100).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " of " + all.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " MB");
        int bx = x + 30, by = y + 166, b1 = x + wide - 31, room = (b1 - bx - 7) / 15;
        on.Fill(bx, by, b1, by + 28, Picture.White);
        on.Edge(bx, by, b1, by + 28, Picture.Dark, Picture.White);
        for (int i = 0; i < room * percent / 100; i++) on.Fill(bx + 5 + i * 15, by + 5, bx + 16 + i * 15, by + 23, Hot);
        on.Text(x + 30, y + 208, "Your settings and saves stay as they are.", 0x505050);
    }

    // ---- A window in the window: it says something, or asks ----
    string saidTitle, saidWords, saidDo;
    Action asked;
    bool Asking { get { return saidTitle != null; } }
    void Say(string title, string words, string act, Action what) {
        saidTitle = title; saidWords = words; saidDo = act; asked = what;
        boxedFrom = pressed == null ? new[] { W / 2 - 20, H / 2, W / 2 + 20 } : new[] { pressed.X0, pressed.Y0, pressed.X1 };
        boxed = life.Elapsed.TotalSeconds;
        if (act != waits) Sounds.Play(title == "One thing first" ? Sounds.Ding : Sounds.Wrong);
        Animate();
        Draw();
    }
    void Hush() { saidTitle = null; Draw(); }
    void Yes() { var what = asked; Hush(); if (what != null) what(); }
    void Box() {
        var lines = Picture.Lines(saidWords, 495);
        int wide = 555, high = 34 + 22 + lines.Count * Step + 20 + 36 + 18, x = (W - wide) / 2, y = (H - high) / 2;
        on.Within();
        double z = Gone("box", boxed) / Boxing;
        if (z < 1) { // (as Windows 98 opened its windows: only the title bar flies out, growing, in steps)
            z = (int)(z * 10) / 10.0;
            Func<int, int, int> way = (a, b) => (int)Math.Round(a + (b - a) * z);
            on.Bar(way(boxedFrom[0], x + 6), way(boxedFrom[1], y + 6), way(boxedFrom[2], x + wide - 7), "", Ink, Hot);
            return;
        }
        on.Window(x, y, x + wide - 1, y + high - 1);
        on.Bar(x + 6, y + 6, x + wide - 7, saidTitle, Ink, Hot);
        for (int i = 0; i < lines.Count; i++) on.Text(x + 30, y + 34 + 22 + i * Step, lines[i]);
        int by = y + high - 18 - 36;
        if (saidDo == waits) return;
        if (saidDo == null) { Button("yes", x + wide / 2 - 67, by, x + wide / 2 + 66, by + 35, "OK", true, true, Yes); return; }
        int half = Picture.Wide(saidDo, Picture.Body, true) + 42;
        Button("yes", x + wide - 24 - 120 - 12 - half, by, x + wide - 24 - 120 - 13, by + 35, saidDo, true, true, Yes);
        Button("no", x + wide - 24 - 120, by, x + wide - 25, by + 35, "Not now", false, true, Hush);
    }
    const string waits = "..."; // (nothing to press: it goes by itself)

    // ---- Updates (Update.cs) ----
    Update update;
    string looked, pretend; // (pretend: the checks' new version)
    string Newer { get { return pretend ?? (update == null ? null : update.Version); } }
    bool updating, looking;
    int percent;
    // (asked as it opens, and again every quarter of an hour while it stays open, until there is one)
    void LookForUpdate() {
        if (still) return;
        LookOnce();
        string every = Environment.GetEnvironmentVariable("SOLO_UPDATE_EVERY"); // (the checks: seconds)
        var again = new DispatcherTimer { Interval = every != null ? TimeSpan.FromSeconds(double.Parse(every)) : TimeSpan.FromMinutes(15) };
        again.Tick += (s, e) => { if (update != null) again.Stop(); else LookOnce(); };
        again.Start();
    }
    void LookOnce() {
        if (looking) return;
        looking = true;
        var look = new Thread(() => {
            string answer;
            var found = Update.Look(out answer);
            window.Dispatcher.BeginInvoke(new Action(() => { 
                looking = false;
                if (found != null && update == null) { blinked = life.Elapsed.TotalSeconds; Sounds.Play(Sounds.News); Animate(); }
                update = found;
                looked = answer;
                Draw();
                if (Environment.GetEnvironmentVariable("SOLO_UPDATE_NOW") == "1") TakeUpdate(); // (the checks: as if Update were pressed)
            }));
        });
        look.IsBackground = true;
        look.Start();
    }
    void Renew() { if (Newer != null) TakeUpdate(); else if (looked == Update.NoAnswer) { looked = null; Draw(); LookOnce(); } }
    // Fetched while a bar fills, then the launcher closes and opens again as the new one
    void TakeUpdate() {
        if (update == null || updating || running != null) return;
        updating = true;
        fetching = life.Elapsed.TotalSeconds;
        Animate();
        percent = 0;
        page = 2;
        Draw();
        var fetch = new Thread(() => {
            try {
                update.Fetch(done => window.Dispatcher.BeginInvoke(new Action(() => { percent = Math.Min(99, done); Draw(); })));
                window.Dispatcher.Invoke(new Action(() => { percent = 100; Draw(); }));
                Thread.Sleep(500); // (the bar is seen full)
                update.Restart();
            } catch (Exception) {
                window.Dispatcher.BeginInvoke(new Action(() => {
                    updating = false;
                    Say("The update didn't work", "Nothing was changed, so you can keep playing. Check your internet connection and try again.", "Try again", TakeUpdate);
                }));
            }
        });
        fetch.IsBackground = true;
        fetch.Start();
    }

    // ---- What it does ----
    void Play() {
        if (running != null || updating) return;
        if (game.File == null) { AskFile(); return; }
        if (!File.Exists(game.Program)) { Say("It isn't there", "The game's program is missing:\n" + game.Program, null, null); return; }
        try { game.Bring(); } catch (Exception error) { Say("It didn't start", "A file could not be put in its place:\n" + error.Message, null, null); return; }
        if (!game.Ready && !tried) { Prepare(); return; }
        DateTime from = DateTime.Now;
        try {
            running = game.Start();
        } catch (Exception error) {
            Say("It didn't start", error.Message, null, null);
            return;
        }
        played = life.Elapsed.TotalSeconds;
        Animate();
        Draw();
        running.Exited += (s, e) => window.Dispatcher.BeginInvoke(new Action(() => {
            int code = running.ExitCode;
            running = null;
            window.WindowState = WindowState.Normal;
            window.Activate();
            Draw();
            if (code != 0 && (DateTime.Now - from).TotalSeconds < 20)
                Say("The game closed right away", "What it said:\n" + (game.LastLine ?? "nothing") + "\n\nIf it is about the file, choose another one.", "Choose a file", ChooseFile);
        }));
        // (out of the way once the game has had a moment to open; back when it closes)
        var wait = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1.2) };
        wait.Tick += (s, e) => { wait.Stop(); if (running != null) Sounds.Awake(false); if (running != null && !still) window.WindowState = WindowState.Minimized; };
        wait.Start();
    }
    // The first time: the portraits, then the game. Without them (tried once) it still plays
    bool tried, preparing;
    void Prepare() {
        try {
            running = game.Prepare();
            preparing = true;
        } catch (Exception error) {
            Say("It didn't start", error.Message, null, null);
            return;
        }
        Say("Getting ready", "Drawing the fighters and the stages from your game file. This can take a minute or two, and only happens once.", waits, null);
        running.Exited += (s, e) => window.Dispatcher.BeginInvoke(new Action(() => {
            int code = running.ExitCode;
            running = null;
            preparing = false;
            Hush();
            if (code == 0 || code == 6) { tried = true; Play(); }
            else Say("That file didn't work", "Third Strike needs the file sfiii3nr1.zip. What the game said:\n" + (game.LastLine ?? "nothing"), "Choose a file", ChooseFile);
        }));
    }
    void AskFile() {
        Say("One thing first", "The game needs your own copy of the arcade game: a file called sfiii3nr1.zip. If you play on Fightcade, it is in the folder Fightcade\\emulator\\fbneo\\ROMs.", "Choose the file", ChooseFile);
    }
    void ChooseFile() {
        var box = new Microsoft.Win32.OpenFileDialog { Title = "Choose sfiii3nr1.zip", Filter = "The arcade game (zip)|*.zip" };
        string now = game.File;
        if (now != null) box.InitialDirectory = IOPath.GetDirectoryName(now);
        if (box.ShowDialog(window) == true) { game.File = box.FileName; }
    }
    void Leave() {
        if (running != null && preparing) try { running.Kill(); } catch (InvalidOperationException) { } // (still getting ready: not left behind)
        window.Close();
    }
    void Confirm() {
        if (running != null || updating || Opens || shortly) return;
        if (Asking) Yes();
        else if (page == 2) Renew();
        else Shortly(Play); // (the click is heard whole before the game takes the sound: the user did not hear it, 2026-12-29)
    }
    void Go(int by) { int to = Math.Max(0, Math.Min(2, page + by)); if (to != page) { Sounds.Play(Sounds.Click); Turn(to); } }
    void Key(object sender, KeyEventArgs e) {
        var k = e.Key;
        if (k == System.Windows.Input.Key.Enter) Confirm();
        else if (k == System.Windows.Input.Key.Escape) { if (updating || saidDo == waits && Asking) { } else if (Asking) Hush(); else Shortly(Leave); }
        else if (Asking || updating || Opens || shortly) return;
        else if (k == System.Windows.Input.Key.Up) Go(-1);
        else if (k == System.Windows.Input.Key.Down) Go(1);
        else if (k == System.Windows.Input.Key.PageUp && page == 1) Scroll(top - Rows + 1);
        else if (k == System.Windows.Input.Key.PageDown && page == 1) Scroll(top + Rows - 1);
        else return;
        e.Handled = true;
    }

    // ---- The checks ----
    void SetUpShot(Application app, string[] shot) {
        window.WindowStartupLocation = WindowStartupLocation.Manual;
        window.Left = -4000;
        window.ShowInTaskbar = window.ShowActivated = false;
        string what = shot.Length > 2 ? shot[2] : "solo";
        if (Environment.GetEnvironmentVariable("SOLO_SOUND") == "1") Sounds.Silent = false;
        looked = Update.Newest;
        if (what.StartsWith("update")) pretend = "9.9";
        if (what == "news" || what == "newsend") page = 1;
        if (what == "updatepage" || what == "updating" || what == "newest") page = 2;
        if (what == "updating") { updating = true; percent = 60; pretend = "9.9"; }
        var wait = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(shot.Length > 3 ? double.Parse(shot[3]) : 600) };
        window.Loaded += (s, e) => {
            if (what == "newsend") Scroll(999);
            if (what == "ask") AskFile();
            if (what == "failed") Say("The game closed right away", "What it said:\nnothing\n\nIf it is about the file, choose another one.", "Choose a file", null);
            if (what == "play") Play();
            if (what.StartsWith("click:")) foreach (string one in what.Substring(6).Split(';')) { // (X,Y>X,Y: pulled from there to there)
                var way = one.Split('>').Select(q => q.Split(',').Select(int.Parse).ToArray()).ToArray();
                mx = way[0][0]; my = way[0][1]; Move(); Press();
                mx = way.Last()[0]; my = way.Last()[1]; Move(); LetGo();
            }
            if (what == "sounds") foreach (string one in new[] { Sounds.Open, Sounds.Click, Sounds.Ding, Sounds.Wrong, Sounds.News }) { // (kept beside the picture, as they are played)
                byte[] all = Sounds.Even(IOPath.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "Media", one));
                new System.Media.SoundPlayer(new MemoryStream(all)).Load();
                File.WriteAllBytes(shot[1] + "." + one, all);
            }
            if (what == "late") { // (with SOLO_SOUND=1: a press on each row, a second apart, heard)
                int n = 0;
                var press = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
                press.Tick += (a, b) => { if (++n < 3) return; mx = 100; my = 235 + 45 * (n % 3); Move(); Press(); LetGo(); Console.WriteLine("pressed " + over + ": " + Sounds.Last); };
                press.Start();
            }
            if (what == "late") Sounds.Awake(true);
            wait.Start();
        };
        wait.Tick += (s, e) => {
            wait.Stop();
            Sounds.Awake(false);
            var picture = new RenderTargetBitmap((int)Math.Round(image.ActualWidth), (int)Math.Round(image.ActualHeight), 96, 96, PixelFormats.Pbgra32);
            picture.Render(image);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(picture));
            using (var to = File.Create(shot[1])) png.Save(to);
            if (what == "play") Console.WriteLine(what + (running != null ? ": running" : ": NOT running"));
            if (running != null) { var its = running; its.EnableRaisingEvents = false; its.Kill(); its.WaitForExit(); }
            Console.WriteLine("last sound: " + Sounds.Last + "; pointer: " + (window.Cursor == Pointers.Hand ? "hand" : window.Cursor == Pointers.Wait ? "hourglass" : "arrow"));
            app.Shutdown();
        };
    }

    // ---- A controller: Start or a face button plays (only while the window is in front) ----
    [StructLayout(LayoutKind.Sequential)] struct Pad { public uint Packet; public ushort Buttons; public byte Left, Right; public short X, Y, RightX, RightY; }
    [DllImport("xinput1_4.dll")] static extern int XInputGetState(int which, out Pad pad);
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr window, int how);
    volatile bool listens; // (the window is in front and no game runs)
    void Pads() {
        window.Activated += (s, e) => listens = !still;
        window.Deactivated += (s, e) => listens = false;
        // (on a thread of its own: asking for a controller that isn't there can take Windows long enough to be seen in what
        // moves. The empty places are asked for only every two seconds)
        var look = new Thread(() => {
            int before = 0xFFFF; // (what is held as the window comes to the front is not a press)
            var next = new int[4];
            for (;; Thread.Sleep(15)) {
                if (!listens) { before = 0xFFFF; Thread.Sleep(60); continue; }
                int now = 0;
                try {
                    for (int i = 0; i < 4; i++) {
                        if (next[i] != 0 && Environment.TickCount - next[i] < 0) continue;
                        Pad pad;
                        if (XInputGetState(i, out pad) == 0) { next[i] = 0; now |= pad.Buttons; }
                        else next[i] = (Environment.TickCount + 2000) | 1;
                    }
                } catch (DllNotFoundException) { return; }
                int pressed = now & ~before;
                before = now;
                if ((pressed & 0xF010) != 0) window.Dispatcher.BeginInvoke(new Action(() => {
                    if (listens && running == null) Confirm();
                }));
            }
        });
        look.IsBackground = true;
        look.Start();
    }
    // Square corners, as they were (Windows 11 rounds them by itself)
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr window, int what, ref int value, int size);
    void Corners() {
        int square = 1;
        try { DwmSetWindowAttribute(new System.Windows.Interop.WindowInteropHelper(window).Handle, 33, ref square, 4); } catch (DllNotFoundException) { }
    }
}
