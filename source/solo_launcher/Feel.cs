// SPDX-License-Identifier: GPL-3.0-only
// What makes the launcher feel like Windows 98: its pointers (drawn here, dot by dot) and its sounds (the player's own Windows still has
// them under their old names; none is in our download, and one that isn't there stays silent).
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Input;

static class Pointers {
    // (#: black, o: white)
    static readonly string[] arrow = {
        "#", "##", "#o#", "#oo#", "#ooo#", "#oooo#", "#ooooo#", "#oooooo#", "#ooooooo#", "#oooooooo#", "#ooooo#####", "#oo#oo#", "#o# #oo#", "##  #oo#", "#    #oo#",
        "     #oo#", "      #oo#", "      #oo#", "       ##" };
    static readonly string[] hand = {
        "     ##", "    #oo#", "    #oo#", "    #oo#", "    #oo#", "    #oo###", "    #oo#oo###", "    #oo#oo#oo##", "    #oo#oo#oo#o#", "### #oo#oo#oo#oo#", "#oo##oooooooo#oo#", "#ooo#ooooooooooo#",
        " #oo#ooooooooooo#", "  #o#ooooooooooo#", "  #oooooooooooo#", "   #ooooooooooo#", "   #ooooooooooo#", "    #ooooooooo#", "    #ooooooooo#", "     #ooooooo#", "     #ooooooo#", "     #########" };
    static readonly string[] glass = {
        "#############", "#ooooooooooo#", "#############", " #ooooooooo#", " #ooooooooo#", " #oo#o#o#oo#", " #ooo#o#ooo#", "  #ooo#ooo#", "   #ooooo#", "    #o#o#", "    #ooo#", "   #oo#oo#", "  #ooooooo#",
        " #oooo#oooo#", " #ooo#o#ooo#", " #oo#o#o#oo#", " #o#o#o#o#o#", "#############", "#ooooooooooo#", "#############" };
    public static Cursor Arrow, Hand, Wait;
    public static void Make(int size) { Arrow = One(arrow, 0, 0, size); Hand = One(hand, 5, 0, size); Wait = One(glass, 6, 10, size); }
    // (a .cur file, made in memory: 32 bits a dot, its rows from the bottom)
    static Cursor One(string[] rows, int hotX, int hotY, int size) {
        int n = 32 * size;
        var to = new MemoryStream();
        var w = new BinaryWriter(to);
        w.Write((short)0); w.Write((short)2); w.Write((short)1);
        w.Write((byte)n); w.Write((byte)n); w.Write((short)0); w.Write((short)(hotX * size)); w.Write((short)(hotY * size));
        w.Write(40 + n * n * 4 + n * n / 8); w.Write(22);
        w.Write(40); w.Write(n); w.Write(n * 2); w.Write((short)1); w.Write((short)32); w.Write(0); w.Write(0); w.Write(0L); w.Write(0L);
        Func<int, int, char> at = (x, y) => y / size < rows.Length && x / size < rows[y / size].Length ? rows[y / size][x / size] : ' ';
        for (int y = n - 1; y >= 0; y--) for (int x = 0; x < n; x++) { char c = at(x, y); w.Write(c == '#' ? unchecked((int)0xFF000000) : c == 'o' ? -1 : 0); }
        for (int y = n - 1; y >= 0; y--) for (int x = 0; x < n; x += 8) { int b = 0; for (int i = 0; i < 8; i++) b = b << 1 | (at(x + i, y) == ' ' ? 1 : 0); w.Write((byte)b); }
        to.Position = 0;
        return new Cursor(to);
    }
}

static class Sounds {
    public static bool Silent; // (the checks)
    public static string Last = "";
    public const string Open = "chimes.wav", Click = "Windows Navigation Start.wav", Ding = "ding.wav", Wrong = "chord.wav", News = "ding.wav";
    // Windows' files are far apart (measured: tada's peak -16 dB, the click's -31, ding's -34: hardly heard), so each is brought to one
    // peak, -12 dB; the click, 25 ms long and so heard as much quieter (-12: the user did not hear it; -4 and -9: too loud; -15: gone again), -12 dB; the one as it opens, chimes, soft: -18 dB (tada was annoying: the user). Kept once made; a file of another kind is played as it is
    static readonly Dictionary<string, byte[]> made = new Dictionary<string, byte[]>();
    public static byte[] Even(string file) {
        byte[] b;
        if (made.TryGetValue(file, out b)) return b;
        b = File.ReadAllBytes(file);
        bool plain = false;
        for (int at = 12; at + 8 <= b.Length; ) {
            string part = System.Text.Encoding.ASCII.GetString(b, at, 4);
            int long_ = BitConverter.ToInt32(b, at + 4), from = at + 8;
            if (long_ < 0) break;
            if (part == "fmt ") plain = BitConverter.ToInt16(b, from) == 1 && BitConverter.ToInt16(b, from + 14) == 16;
            if (part == "data" && plain) {
                int end = Math.Min(b.Length, from + long_) - 1, most = 1;
                for (int i = from; i < end; i += 2) most = Math.Max(most, Math.Abs((int)BitConverter.ToInt16(b, i)));
                double by = 32768 * (file.EndsWith(Click) ? 0.25 : file.EndsWith(Open) ? 0.126 : 0.25) / most;
                for (int i = from; i < end; i += 2) { int v = (int)Math.Round(BitConverter.ToInt16(b, i) * by); b[i] = (byte)v; b[i + 1] = (byte)(v >> 8); }
                break;
            }
            at = from + long_ + (long_ & 1);
        }
        return made[file] = b;
    }
    // Headphones that nothing plays to fall asleep and miss the first moment of what comes: all of a click. So while the launcher is in front,
    // silence plays to them, round and round (not longer: Windows does not go to sleep while something plays)
    [StructLayout(LayoutKind.Sequential, Pack = 1)] struct Kind { public short Tag, Sides; public int Rate, Bytes; public short Each, Bits, More; }
    [StructLayout(LayoutKind.Sequential)] struct Head { public IntPtr Data; public int Long, Used; public IntPtr Mine; public int Flags, Times; public IntPtr Next, Kept; }
    [DllImport("winmm.dll")] static extern int waveOutOpen(out IntPtr to, int which, ref Kind kind, IntPtr call, IntPtr mine, int flags);
    [DllImport("winmm.dll")] static extern int waveOutPrepareHeader(IntPtr to, IntPtr head, int size);
    [DllImport("winmm.dll")] static extern int waveOutUnprepareHeader(IntPtr to, IntPtr head, int size);
    [DllImport("winmm.dll")] static extern int waveOutWrite(IntPtr to, IntPtr head, int size);
    [DllImport("winmm.dll")] static extern int waveOutReset(IntPtr to);
    [DllImport("winmm.dll")] static extern int waveOutClose(IntPtr to);
    static IntPtr stream, head;
    static readonly int size = Marshal.SizeOf(typeof(Head));
    public static void Awake(bool on) {
        if (Silent || on == (stream != IntPtr.Zero)) return;
        if (!on) {
            waveOutReset(stream);
            waveOutUnprepareHeader(stream, head, size);
            waveOutClose(stream);
            Marshal.FreeHGlobal(((Head)Marshal.PtrToStructure(head, typeof(Head))).Data);
            Marshal.FreeHGlobal(head);
            stream = IntPtr.Zero;
            return;
        }
        const int all = 44100 * 4;
        var kind = new Kind { Tag = 1, Sides = 2, Rate = 44100, Bytes = 44100 * 4, Each = 4, Bits = 16 };
        if (waveOutOpen(out stream, -1, ref kind, IntPtr.Zero, IntPtr.Zero, 0) != 0) { stream = IntPtr.Zero; return; } // (no sound device)
        var one = new Head { Data = Marshal.AllocHGlobal(all), Long = all };
        Marshal.Copy(new byte[all], 0, one.Data, all);
        head = Marshal.AllocHGlobal(size);
        Marshal.StructureToPtr(one, head, false);
        waveOutPrepareHeader(stream, head, size);
        one = (Head)Marshal.PtrToStructure(head, typeof(Head));
        one.Flags |= 4 | 8; // (where it begins again and where it ends, for ever)
        one.Times = -1;
        Marshal.StructureToPtr(one, head, false);
        waveOutWrite(stream, head, size);
    }
    static System.Media.SoundPlayer now; // (kept, or it could be cleared away while it plays)
    public static void Play(string name) {
        Last = name;
        if (Silent) return;
        try {
            string file = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "Media", name);
            if (!File.Exists(file)) return;
            now = new System.Media.SoundPlayer(new MemoryStream(Even(file)));
            now.Play();
        } catch (Exception) { }
    }
}
