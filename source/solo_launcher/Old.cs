// SPDX-License-Identifier: GPL-3.0-only
// The real Windows pictures (the user, 2026-12-30: "the file icon should be ripped from win98 same with the paper trail animation"): read from the player's own Windows as the
// launcher runs, as its sounds and letters are (Feel.cs, View.cs). None of them is in this program or its download. A Windows without one: null, and ours is drawn.
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;

static class Old {
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern IntPtr LoadLibraryEx(string file, IntPtr none, uint how);
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern IntPtr FindResource(IntPtr of, IntPtr name, IntPtr kind);
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern IntPtr FindResource(IntPtr of, IntPtr name, string kind);
    [DllImport("kernel32")] static extern IntPtr LoadResource(IntPtr of, IntPtr what);
    [DllImport("kernel32")] static extern IntPtr LockResource(IntPtr what);
    [DllImport("kernel32")] static extern int SizeofResource(IntPtr of, IntPtr what);

    static byte[] Bytes(IntPtr of, IntPtr found) {
        if (found == IntPtr.Zero) throw new FileNotFoundException();
        var all = new byte[SizeofResource(of, found)];
        Marshal.Copy(LockResource(LoadResource(of, found)), all, 0, all.Length);
        return all;
    }
    static IntPtr Open(string file) { // (only to read from)
        IntPtr one = LoadLibraryEx(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), file), IntPtr.Zero, 2);
        if (one == IntPtr.Zero) throw new FileNotFoundException();
        return one;
    }

    // An icon: its number in the file, how large and of how many bits a dot
    public static Picture Icon(string file, int name, int size, int bits) {
        try {
            IntPtr of = Open(file);
            byte[] group = Bytes(of, FindResource(of, (IntPtr)name, (IntPtr)14));
            for (int i = 0, at = 6; i < BitConverter.ToUInt16(group, 4); i++, at += 14) {
                if (group[at] != size || BitConverter.ToUInt16(group, at + 6) != bits) continue;
                byte[] d = Bytes(of, FindResource(of, (IntPtr)BitConverter.ToUInt16(group, at + 12), (IntPtr)3));
                int head = BitConverter.ToInt32(d, 0), used = BitConverter.ToInt32(d, 32), many = used == 0 ? 1 << bits : used, from = head + many * 4, row = (size * bits + 31) / 32 * 4, holes = from + row * size, holesRow = (size + 31) / 32 * 4;
                var p = new Picture(size, size);
                for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
                    int up = size - 1 - y, c = d[from + up * row + x * bits / 8] >> (8 - bits - x * bits % 8) & (1 << bits) - 1;
                    p.Dots[y * size + x] = (d[holes + up * holesRow + x / 8] >> (7 - x % 8) & 1) != 0 ? -1 : Colour(d, head, c);
                }
                return p;
            }
        } catch (Exception) { }
        return null;
    }
    static int Colour(byte[] d, int table, int c) { return d[table + c * 4 + 2] << 16 | d[table + c * 4 + 1] << 8 | d[table + c * 4]; }

    // The download's: a globe, a sheet of paper on its way, a folder (Internet Explorer's own, 29 pictures of 272 x 60, ten a second)
    public static List<Picture> Download() {
        try {
            IntPtr of = Open("ieframe.dll");
            byte[] b = Bytes(of, FindResource(of, (IntPtr)544, "AVI"));
            int f = Find(b, "strf", 0) + 8, wide = BitConverter.ToInt32(b, f + 4), high = BitConverter.ToInt32(b, f + 8), at = Find(b, "movi", 0) + 4;
            if (BitConverter.ToUInt16(b, f + 14) != 8 || BitConverter.ToInt32(b, f + 16) != 1 || wide > 400 || high > 200) return null;
            var now = new byte[wide * high];
            var all = new List<Picture>();
            while (at + 8 <= b.Length && b[at] == '0') {
                int n = BitConverter.ToInt32(b, at + 4);
                if (b[at + 2] == 'd') {
                    int x = 0, y = high - 1, q = at + 8, end = q + n;
                    while (q + 1 < end) { // (runs: so many of one colour; or 0 and what to do)
                        int many = b[q], v = b[q + 1];
                        q += 2;
                        if (many > 0) for (; many > 0; many--, x++) { if (x < wide && y >= 0) now[y * wide + x] = (byte)v; }
                        else if (v == 0) { x = 0; y--; }
                        else if (v == 1) break;
                        else if (v == 2) { x += b[q]; y -= b[q + 1]; q += 2; }
                        else { for (int k = 0; k < v; k++, x++) if (x < wide && y >= 0) now[y * wide + x] = b[q + k]; q += v + (v & 1); }
                    }
                    var p = new Picture(wide, high);
                    int clear = now[0];
                    for (int i = 0; i < now.Length; i++) p.Dots[i] = now[i] == clear ? -1 : Colour(b, f + 40, now[i]);
                    all.Add(p);
                }
                at += 8 + n + (n & 1);
            }
            return all.Count > 0 && Explored(all) ? all : null;
        } catch (Exception) { return null; }
    }
    // Its globe taken out and Explorer's "e" put there, behind the paper (the user: "the globe needs to change to be Windows Explorer")
    static bool Explored(List<Picture> all) {
        Picture e = Old.Icon("ieframe.dll", 190, 32, 8);
        if (e == null) return false;
        const int room = 44; // (the globe is in the first 44 columns: the first picture's, where no paper is yet)
        int wide = all[0].W, high = all[0].H, x0 = wide, x1 = -1, y0 = high, y1 = -1;
        var first = (int[])all[0].Dots.Clone();
        for (int y = 0; y < high; y++) for (int x = 0; x < room; x++) if (first[y * wide + x] >= 0) { x0 = Math.Min(x0, x); x1 = Math.Max(x1, x); y0 = Math.Min(y0, y); y1 = Math.Max(y1, y); }
        int left = (x0 + x1 + 1 - e.W) / 2, top = (y0 + y1 + 1 - e.H) / 2;
        foreach (Picture p in all)
            for (int y = 0; y < high; y++) for (int x = 0; x < room; x++) {
                int i = y * wide + x, u = x - left, v = y - top;
                if (p.Dots[i] == first[i]) p.Dots[i] = u >= 0 && v >= 0 && u < e.W && v < e.H ? e.Dots[v * e.W + u] : -1;
            }
        return true;
    }
    static int Find(byte[] b, string what, int from) {
        for (int i = from; i + 4 <= b.Length; i++) if (b[i] == what[0] && b[i + 1] == what[1] && b[i + 2] == what[2] && b[i + 3] == what[3]) return i;
        throw new InvalidDataException();
    }
}
