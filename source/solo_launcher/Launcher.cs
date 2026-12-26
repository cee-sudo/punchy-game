// SPDX-License-Identifier: GPL-3.0-only
// The launcher of Third Strike: Solo Edition. Where the game's program is: games.ini. What it looks like and says is in the look folder
// beside it (launcher.xaml, news.txt, logo.png), read as it starts, so most changes need no new program.
// Built by tools/sf3.py with the C# compiler that is part of Windows (C# 5).
// (the checks: Launcher.exe --shot FILE.png [solo|ask|play|playagain|speed|opening|update|updatenow] [MILLISECONDS]: a picture of the
// window, never on the screen; play: the game is started too, and stopped after the picture)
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
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Effects;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;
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
    public bool Ready { get { return System.IO.File.Exists(Portraits) || System.IO.File.Exists(IOPath.Combine(IOPath.GetDirectoryName(Program), "solo_fighters.bin")); } }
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
    public static readonly string Data = Environment.GetEnvironmentVariable("SOLO_HOME") ?? IOPath.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "SF3comp");

    Window window;
    Game game;
    Process running;
    bool still;
    Action asked;
    readonly Random dice = new Random(3);

    T Get<T>(string name) where T : class { return window.FindName(name) as T; }

    static DoubleAnimation To(double to, double seconds, double after = 0, IEasingFunction ease = null, double? from = null) {
        return new DoubleAnimation { To = to, From = from, Duration = TimeSpan.FromSeconds(seconds), BeginTime = TimeSpan.FromSeconds(after), EasingFunction = ease ?? new CubicEase() };
    }

    [STAThread]
    static void Main(string[] args) {
        Update.Begin();
        bool first;
        using (var one = new Mutex(true, "ThirdStrikeLauncher", out first)) {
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

    // (read whole at once, so that an update can replace the file while the launcher is open)
    static BitmapImage FromFile(string file) {
        var one = new BitmapImage();
        one.BeginInit();
        one.CacheOption = BitmapCacheOption.OnLoad;
        one.UriSource = new Uri(file);
        one.EndInit();
        return one;
    }
    void Run(string[] shot) {
        var app = new Application();
        using (var file = File.OpenRead(IOPath.Combine(Here, "look", "launcher.xaml"))) window = (Window)XamlReader.Load(file);
        var places = new Ini(IOPath.Combine(Here, "games.ini"));
        game = new Game { OldName = "sfiii3dev", Program = Full(places.Get("solo", "program")), Home = IOPath.Combine(Data, "Games", places.Get("solo", "home") ?? "Street Fighter III 3rd Strike Solo Test") };
        string logo = IOPath.Combine(Here, "look", "logo.png");
        if (File.Exists(logo)) Get<Image>("Logo").Source = FromFile(logo);
        string icon = IOPath.Combine(Here, "look", "icon.ico");
        if (File.Exists(icon)) window.Icon = BitmapFrame.Create(new Uri(icon), BitmapCreateOptions.None, BitmapCacheOption.OnLoad);
        ReadNews();
        Rays(Get<Canvas>("SoloRays"), Color.FromRgb(0xE0, 0x30, 0x08), 150);
        Embers(Get<Canvas>("Embers"));

        Get<Grid>("Bar").MouseLeftButtonDown += (s, e) => { if (e.ButtonState == MouseButtonState.Pressed) window.DragMove(); };
        Get<Button>("Shut").Click += (s, e) => Leave();
        Get<Button>("Small").Click += (s, e) => window.WindowState = WindowState.Minimized;
        Get<Button>("SoloPlay").Click += (s, e) => Play();
        Get<Button>("Update").Click += (s, e) => TakeUpdate();
        Get<Button>("GitHub").Click += (s, e) => { var page = ((Button)s).Tag as string; if (page != null && page.StartsWith("https://")) Process.Start(page); };
        Get<Button>("SaidDo").Click += (s, e) => { Hush(); if (asked != null) asked(); };
        Get<Button>("SaidNo").Click += (s, e) => Hush();
        window.PreviewKeyDown += Key;
        window.Activated += (s, e) => ReadNews(); // (an update put in place meanwhile)
        window.SourceInitialized += (s, e) => Corners();
        // (once the first picture is up and nothing is left to load, so that nothing that moves has to skip)
        foreach (string name in new[] { "Logo", "SoloPlay", "News" }) Get<FrameworkElement>(name).Opacity = 0;
        window.ContentRendered += (s, e) => window.Dispatcher.BeginInvoke(new Action(ComeIn), DispatcherPriority.ApplicationIdle);
        Pads();
        still = shot != null;
        atOnce = shot != null && shot.Length > 2 && shot[2] == "updatenow";
        LookForUpdate(shot != null && shot.Length > 2 && shot[2].StartsWith("update"));
        if (shot != null) {
            still = true;
            window.WindowStartupLocation = WindowStartupLocation.Manual;
            window.Left = -4000;
            window.ShowInTaskbar = window.ShowActivated = false;
            string page = shot.Length > 2 ? shot[2] : "solo";
            var wait = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(shot.Length > 3 ? double.Parse(shot[3]) : 2500) };
            // (speed: how smoothly it moves, from half a second in)
            int seen = 0;
            double longest = 0, last = 0;
            var clock = new Stopwatch();
            TimeSpan used = TimeSpan.Zero, drawn = TimeSpan.Zero;
            if (page == "speed" || page == "opening") {
                int from = page == "speed" ? 500 : 0;
                var begin = cameIn;
                CompositionTarget.Rendering += (s, e) => {
                    if (!begin.IsRunning || begin.ElapsedMilliseconds < from || (from == 0 && begin.ElapsedMilliseconds > 1300) || ((RenderingEventArgs)e).RenderingTime == drawn) return;
                    drawn = ((RenderingEventArgs)e).RenderingTime;
                    if (!clock.IsRunning) { clock.Start(); used = Process.GetCurrentProcess().TotalProcessorTime; return; }
                    seen++;
                    longest = Math.Max(longest, clock.Elapsed.TotalMilliseconds - last);
                    last = clock.Elapsed.TotalMilliseconds;
                };
            }
            window.Loaded += (s, e) => {
                if (page == "ask") AskFile();
                if (page == "hover") foreach (string b in new[] { "GitHub", "Shut" }) Get<Button>(b).RaiseEvent(new MouseEventArgs(Mouse.PrimaryDevice, 0) { RoutedEvent = UIElement.MouseEnterEvent });
                if (page.StartsWith("play")) Play();
                wait.Start();
            };
            wait.Tick += (s, e) => {
                wait.Stop();
                Picture(shot[1]);
                if (page == "speed" || page == "opening") Console.WriteLine("frames " + seen + ", a second " + (seen / clock.Elapsed.TotalSeconds).ToString("0") + ", longest " + longest.ToString("0") + " ms, processor " + ((Process.GetCurrentProcess().TotalProcessorTime - used).TotalSeconds / clock.Elapsed.TotalSeconds * 100).ToString("0") + "%");
                if (page == "playagain" && running != null) { // (closed and started again at once, as a player may)
                    running.Kill();
                    page = "playagain, the second time";
                    var again = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(30) };
                    again.Tick += (a, b) => { if (running == null) { again.Stop(); Hush(); Play(); wait.Start(); } };
                    again.Start();
                    return;
                }
                if (page.StartsWith("play")) Console.WriteLine(page + (running != null ? ": running" : ": NOT running"));
                if (running != null) { var its = running; its.EnableRaisingEvents = false; its.Kill(); its.WaitForExit(); }
                app.Shutdown();
            };
        }
        app.Run(window);
    }
    static string Full(string path) { return IOPath.GetFullPath(IOPath.Combine(Here, path ?? "")); }

    // ---- What it shows ----
    void ReadNews() {
        string[] lines = File.ReadAllLines(IOPath.Combine(Here, "look", "news.txt")).Where(l => l.Trim() != "").ToArray();
        string version = "Version " + (lines.Length > 0 ? lines[0] : "?");
        if (Get<TextBlock>("Version").Text == version) return;
        Get<TextBlock>("Version").Text = version;
        var list = Get<StackPanel>("NewsLines");
        list.Children.Clear();
        foreach (string line in lines.Skip(1)) {
            var row = new DockPanel { Margin = new Thickness(0, 0, 0, 13) };
            var mark = new Border { Width = 7, Height = 7, CornerRadius = new CornerRadius(2), Background = (Brush)window.FindResource("Fire"), Margin = new Thickness(3, 8, 13, 0), VerticalAlignment = VerticalAlignment.Top };
            row.Children.Add(mark);
            row.Children.Add(new TextBlock { Text = line, TextWrapping = TextWrapping.Wrap, FontSize = 16, LineHeight = 22 });
            list.Children.Add(row);
        }
    }

    // ---- What moves ----
    // The window opens: the logo fades in, while the button and the words come in
    readonly Stopwatch cameIn = new Stopwatch();
    void ComeIn() {
        cameIn.Start();
        var logo = Get<Image>("Logo");
        var hang = new TranslateTransform();
        logo.RenderTransform = hang;
        logo.Opacity = 0;
        logo.BeginAnimation(UIElement.OpacityProperty, To(1, 1.1, 0.15, new SineEase { EasingMode = EasingMode.EaseInOut }));
        hang.BeginAnimation(TranslateTransform.YProperty, new DoubleAnimation(0, -7, TimeSpan.FromSeconds(3.2)) { BeginTime = TimeSpan.FromSeconds(1.4), AutoReverse = true, RepeatBehavior = RepeatBehavior.Forever, EasingFunction = new SineEase { EasingMode = EasingMode.EaseInOut } });
        Arrive(Get<Button>("SoloPlay"), 0, 60, 0.45);
        Arrive(Get<StackPanel>("News"), 90, 0, 0.55);
    }
    static void Arrive(FrameworkElement what, double x, double y, double after) {
        var move = new TranslateTransform(x, y);
        what.RenderTransform = move;
        what.Opacity = 0;
        var ease = new BackEase { Amplitude = 0.25 };
        move.BeginAnimation(TranslateTransform.XProperty, To(0, 0.4, after, ease));
        move.BeginAnimation(TranslateTransform.YProperty, To(0, 0.4, after, ease));
        what.BeginAnimation(UIElement.OpacityProperty, To(1, 0.25, after));
    }
    // Rays from behind the logo, of random widths and strengths, turning slowly: two layers, the other way round each
    void Rays(Canvas on, Color colour, double turn) {
        const double x = 354, y = 240, far = 1150;
        for (int layer = 0; layer < 2; layer++) {
            var all = new Canvas { RenderTransform = new RotateTransform(0, x, y) };
            for (double at = 0; at < 360; ) {
                double wide = 1.5 + dice.NextDouble() * (layer == 0 ? 9 : 4), light = 0.05 + dice.NextDouble() * dice.NextDouble() * 0.55;
                Func<double, Point> point = degrees => new Point(x + Math.Cos(degrees * Math.PI / 180) * far, y + Math.Sin(degrees * Math.PI / 180) * far);
                var ray = new StreamGeometry();
                using (var pen = ray.Open()) {
                    pen.BeginFigure(new Point(x, y), true, true);
                    pen.LineTo(point(at), false, false);
                    pen.LineTo(point(at + wide), false, false);
                }
                ray.Freeze();
                all.Children.Add(new System.Windows.Shapes.Path { Data = ray, Fill = new SolidColorBrush(colour) { Opacity = light } });
                at += wide * (1 + dice.NextDouble());
            }
            all.CacheMode = new BitmapCache(0.6); // (drawn once, then only turned)
            on.Children.Add(all);
            var spin = new DoubleAnimation(0, layer == 0 ? 360 : -360, TimeSpan.FromSeconds(Math.Abs(turn) * (layer == 0 ? 1 : 1.6))) { RepeatBehavior = RepeatBehavior.Forever };
            all.RenderTransform.BeginAnimation(RotateTransform.AngleProperty, spin);
        }
    }
    // Sparks drifting up
    void Embers(Canvas on) {
        for (int i = 0; i < 26; i++) {
            double size = 1.5 + dice.NextDouble() * 3, time = 5 + dice.NextDouble() * 8, x = dice.NextDouble() * 1040;
            var one = new Rectangle { Width = size * 1.4, Height = size * 1.4, RadiusX = size, RadiusY = size, Fill = new SolidColorBrush(Color.FromRgb(0xFF, 0xB8, 0x60)), Opacity = 0 };
            var move = new TranslateTransform(x, 660);
            one.RenderTransform = new TransformGroup { Children = { move } };
            on.Children.Add(one);
            TimeSpan after = TimeSpan.FromSeconds(-dice.NextDouble() * time);
            move.BeginAnimation(TranslateTransform.YProperty, new DoubleAnimation(660, 120 + dice.NextDouble() * 260, TimeSpan.FromSeconds(time)) { BeginTime = after, RepeatBehavior = RepeatBehavior.Forever });
            move.BeginAnimation(TranslateTransform.XProperty, new DoubleAnimation(x, x + 30 + dice.NextDouble() * 90, TimeSpan.FromSeconds(time)) { BeginTime = after, RepeatBehavior = RepeatBehavior.Forever });
            var fade = new DoubleAnimationUsingKeyFrames { BeginTime = after, RepeatBehavior = RepeatBehavior.Forever, Duration = TimeSpan.FromSeconds(time) };
            fade.KeyFrames.Add(new LinearDoubleKeyFrame(0, KeyTime.FromPercent(0)));
            fade.KeyFrames.Add(new LinearDoubleKeyFrame(0.25 + dice.NextDouble() * 0.5, KeyTime.FromPercent(0.2)));
            fade.KeyFrames.Add(new LinearDoubleKeyFrame(0, KeyTime.FromPercent(1)));
            one.BeginAnimation(UIElement.OpacityProperty, fade);
        }
    }

    // ---- Updates (Update.cs) ----
    Update update;
    bool updating, atOnce; // (atOnce: the checks' updatenow)
    // (asked as it opens, and again every quarter of an hour while it stays open, until there is one)
    void LookForUpdate(bool asked) {
        if (still && !asked) return;
        LookOnce();
        string every = Environment.GetEnvironmentVariable("SOLO_UPDATE_EVERY"); // (the checks: seconds)
        var again = new DispatcherTimer { Interval = every != null ? TimeSpan.FromSeconds(double.Parse(every)) : TimeSpan.FromMinutes(15) };
        again.Tick += (s, e) => { if (update != null) again.Stop(); else LookOnce(); };
        again.Start();
    }
    void LookOnce() {
        var look = new Thread(() => {
            var found = Update.Look();
            if (found != null) window.Dispatcher.BeginInvoke(new Action(() => {
                update = found;
                var button = Get<Button>("Update");
                button.ToolTip = "Version " + found.Version + " is ready. Press to update";
                button.Visibility = Visibility.Visible;
                if (atOnce) TakeUpdate();
            }));
        });
        look.IsBackground = true;
        look.Start();
    }
    // Fetched while a bar fills, then the launcher closes and opens again as the new one
    void TakeUpdate() {
        if (update == null || updating || running != null) return;
        updating = true;
        Say("Updating", "Getting version " + update.Version + ". The launcher opens again when it's done.", null, null);
        Get<Button>("SaidDo").Visibility = Visibility.Collapsed;
        Get<Grid>("SaidBar").Visibility = Visibility.Visible;
        Percent(0);
        var fetch = new Thread(() => {
            try {
                update.Fetch(done => window.Dispatcher.BeginInvoke(new Action(() => Percent(done))));
                window.Dispatcher.Invoke(new Action(() => { Percent(100); Get<TextBlock>("SaidWords").Text = "Putting it in place. The launcher opens again in a moment."; }));
                Thread.Sleep(500); // (the bar is seen full)
                update.Restart();
            } catch (Exception) {
                window.Dispatcher.BeginInvoke(new Action(() => {
                    updating = false;
                    Say("The update didn't work", "Nothing was changed, so you can keep playing. Check your internet connection and try again.", "TRY AGAIN", TakeUpdate);
                }));
            }
        });
        fetch.IsBackground = true;
        fetch.Start();
    }
    void Percent(int done) { Get<Border>("SaidFill").BeginAnimation(FrameworkElement.WidthProperty, To(Get<Grid>("SaidBar").Width * Math.Min(100, Math.Max(0, done)) / 100, 0.2, 0, null)); }

    // ---- What it does ----
    void Play() {
        if (running != null) return;
        if (game.File == null) { AskFile(); return; }
        if (!File.Exists(game.Program)) { Say("It isn't there", "The game's program is missing:\n" + game.Program, null, null); return; }
        var button = Get<Button>("SoloPlay");
        if (!game.Ready && !tried) { Prepare(button); return; }
        DateTime from = DateTime.Now;
        try {
            running = game.Start();
        } catch (Exception error) {
            Say("It didn't start", error.Message, null, null);
            return;
        }
        button.Content = "PLAYING";
        button.IsEnabled = false;
        running.Exited += (s, e) => window.Dispatcher.BeginInvoke(new Action(() => {
            int code = running.ExitCode;
            running = null;
            button.Content = "PLAY";
            button.IsEnabled = true;
            window.WindowState = WindowState.Normal;
            window.Activate();
            if (code != 0 && (DateTime.Now - from).TotalSeconds < 20)
                Say("The game closed right away", "What it said:\n" + (game.LastLine ?? "nothing") + "\n\nIf it is about the file, choose another one.", "CHOOSE A FILE", ChooseFile);
        }));
        // (out of the way once the game has had a moment to open; back when it closes)
        var wait = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1.2) };
        wait.Tick += (s, e) => { wait.Stop(); if (running != null && !still) window.WindowState = WindowState.Minimized; };
        wait.Start();
    }
    // The first time: the portraits, then the game. Without them (tried once) it still plays
    bool tried;
    void Prepare(Button button) {
        try {
            running = game.Prepare();
        } catch (Exception error) {
            Say("It didn't start", error.Message, null, null);
            return;
        }
        button.Content = "GETTING READY";
        button.IsEnabled = false;
        Say("Getting ready", "Drawing the fighters from your game file. This takes a few seconds, and only happens once.", null, null);
        Get<Button>("SaidDo").Visibility = Visibility.Collapsed;
        running.Exited += (s, e) => window.Dispatcher.BeginInvoke(new Action(() => {
            int code = running.ExitCode;
            running = null;
            button.Content = "PLAY";
            button.IsEnabled = true;
            Hush();
            if (code == 0 || code == 6) { tried = true; Play(); }
            else Say("That file didn't work", "Third Strike needs the file sfiii3nr1.zip. What the game said:\n" + (game.LastLine ?? "nothing"), "CHOOSE A FILE", ChooseFile);
        }));
    }
    void AskFile() {
        Say("One thing first", "The game needs your own copy of the arcade game: a file called sfiii3nr1.zip. If you play on Fightcade, it is in the folder Fightcade\\emulator\\fbneo\\ROMs.", "CHOOSE THE FILE", ChooseFile);
    }
    void ChooseFile() {
        var box = new Microsoft.Win32.OpenFileDialog { Title = "Choose sfiii3nr1.zip", Filter = "The arcade game (zip)|*.zip" };
        string now = game.File;
        if (now != null) box.InitialDirectory = IOPath.GetDirectoryName(now);
        if (box.ShowDialog(window) == true) { game.File = box.FileName; }
    }
    void Say(string title, string words, string act, Action what) {
        Get<TextBlock>("SaidTitle").Text = title.ToUpperInvariant();
        Get<TextBlock>("SaidWords").Text = words;
        Get<Button>("SaidDo").Content = act ?? "OK";
        Get<Button>("SaidDo").Visibility = Visibility.Visible;
        Get<Button>("SaidNo").Visibility = act == null ? Visibility.Collapsed : Visibility.Visible;
        Get<Grid>("SaidBar").Visibility = Visibility.Collapsed;
        asked = what;
        var said = Get<Border>("Said");
        said.Visibility = Visibility.Visible;
        said.BeginAnimation(UIElement.OpacityProperty, To(1, 0.16, 0, null, 0));
    }
    void Hush() { Get<Border>("Said").Visibility = Visibility.Collapsed; }
    bool Asking { get { return Get<Border>("Said").Visibility == Visibility.Visible; } }
    void Leave() {
        if (running != null && !game.Ready) try { running.Kill(); } catch (InvalidOperationException) { } // (still getting ready: not left behind)
        var fade = To(0, 0.14);
        fade.Completed += (s, e) => window.Close();
        window.BeginAnimation(UIElement.OpacityProperty, fade);
    }
    void Confirm() {
        if (running != null || updating) return;
        if (Asking) { Hush(); if (asked != null) asked(); }
        else Play();
    }
    void Key(object sender, KeyEventArgs e) {
        if (e.Key == System.Windows.Input.Key.Enter) Confirm();
        else if (e.Key == System.Windows.Input.Key.Escape) { if (updating) { } else if (Asking) Hush(); else Leave(); }
        else return;
        e.Handled = true;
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
    // Corners slightly round, by Windows itself (11; a plain corner before it)
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr window, int what, ref int value, int size);
    void Corners() {
        int round = 2;
        try { DwmSetWindowAttribute(new System.Windows.Interop.WindowInteropHelper(window).Handle, 33, ref round, 4); } catch (DllNotFoundException) { }
    }

    void Picture(string file) {
        var frame = Get<Border>("Frame");
        var picture = new RenderTargetBitmap((int)frame.ActualWidth, (int)frame.ActualHeight, 96, 96, PixelFormats.Pbgra32);
        picture.Render(frame);
        var png = new PngBitmapEncoder();
        png.Frames.Add(BitmapFrame.Create(picture));
        using (var to = File.Create(file)) png.Save(to);
    }
}
