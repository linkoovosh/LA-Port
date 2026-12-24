// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Web.Script.Serialization;

namespace Modmee.Setup
{
    public sealed class Installation
    {
        public const string Upgrade = "0.8.0";
        public readonly string Root, Kind, VersionText, LmbRoot;
        public readonly bool CanUpgrade, IsLmb, HasSlots;
        public readonly int SlotCount;
        public readonly string Note;
        static readonly StringComparer Paths = StringComparer.OrdinalIgnoreCase;

        public override string ToString() { return Kind + "    " + Root; }

        static string Value(Dictionary<string, object> data, string field)
        {
            object value;
            return data.TryGetValue(field, out value) ? value as string : null;
        }

        public Installation(string folder)
        {
            Root = Path.GetFullPath(folder).TrimEnd('\\');
            if (Root.Length < 3 || !Directory.Exists(Root))
                throw new IOException("Select a VISE installation folder.");
            Files.NoLinks(Root);
            string core = Files.At(Root, "vise_core.dll");
            string plugins = Files.At(Root, "plugins");
            string json = Files.At(Root, "vise-bundle.json");
            if (!File.Exists(core) || !Directory.Exists(plugins) ||
                !(File.Exists(json) || File.Exists(Files.At(Root, "plugins/vise-menu.asi"))))
                throw new IOException("VISE was not found. Select the folder containing vise_core.dll and plugins.");
            var parent = Directory.GetParent(Root);
            string outer = parent.FullName;
            bool lmbTree = Paths.Equals(Path.GetFileName(Root), "vise") && Paths.Equals(parent.Name, "bin");
            bool direct = Paths.Equals(Path.GetFileName(Root), "bin");
            string home = lmbTree && parent.Parent != null ? parent.Parent.FullName : direct ? outer : null;
            bool vodka = File.Exists(Path.Combine(Root, "vodka.exe")) ||
                (home != null && File.Exists(Path.Combine(home, "vodka.exe")));
            bool desktop = home != null && File.Exists(Path.Combine(home, "larp-launcher.exe"));
            bool scripts = home != null && File.Exists(Path.Combine(home, "launcher.cmd"));
            bool runner = home != null && File.Exists(Path.Combine(home, "bin", "larp.exe"));
            bool classic = lmbTree && File.Exists(Files.At(outer, "mods/vise_loader.dll"));
            if (lmbTree && !classic && (scripts || desktop))
                throw new IOException(@"LMB is missing bin\mods\vise_loader.dll. Restore the LMB loader first.");
            // VISE can also sit beside the runtime. A loader or version number
            // alone is not enough to authorize writes above the VISE folder.
            bool scriptPair = scripts && runner && File.Exists(Path.Combine(home,"bin","launcher.ps1")) &&
                File.Exists(Path.Combine(home,"bin","launch.ps1"));
            IsLmb = classic || (direct && (desktop || scriptPair) && runner && !vodka);
            if (IsLmb && !vodka && runner && (desktop || scriptPair))
            {
                Files.At(home,"bin/larp.exe");
                if (desktop) Files.At(home,"larp-launcher.exe");
                if (scriptPair)
                {
                    Files.At(home,"launcher.cmd");
                    Files.At(home,"bin/launch.ps1");
                    Files.At(home,"bin/launcher.ps1");
                }
                LmbRoot = home;
            }
            Kind = IsLmb ? "LMB" : vodka ? "Vodka" : "VISE";
            SlotCount = Directory.GetFiles(plugins, "modmee_character_*.asi").Length;
            HasSlots = SlotCount != 0;
            VersionText = "unknown";
            Note = "Version unknown. Only the editor can be installed.";
            if (!File.Exists(json)) return;
            if (new FileInfo(json).Length > 65536)
                throw new InvalidDataException("Unexpected VISE manifest size.");
            var data = new JavaScriptSerializer().Deserialize<Dictionary<string, object>>(File.ReadAllText(json));
            if (data == null || Value(data, "platform") != "windows-x64" ||
                Value(data, "core_library") != "vise_core.dll")
                throw new InvalidDataException("Expected a Windows x64 VISE installation.");
            Version current;
            if (!Version.TryParse(Value(data, "version"), out current)) return;
            VersionText = current.ToString();
            if (current >= new Version(Upgrade))
                Note = "VISE is current or newer. No runtime update needed.";
            else if (Value(data, "target_build") != "1.0.2.1" || Value(data,"schema") != "vise.bundle_manifest.v1")
                Note = "Different game build or VISE layout. Runtime update unavailable.";
            else
            {
                CanUpgrade = true;
                Note = current < new Version("0.5.2")
                    ? "Older runtime. Custom characters need VISE hook support."
                    : "The VISE update is optional. Modmee checks features at runtime.";
            }
        }

        // Only inspect the chosen folder and known layouts. Never crawl drives.
        public static List<Installation> Find(string folder, out string error)
        {
            var result = new List<Installation>();
            error = null;
            var start = new DirectoryInfo(folder);
            if (!start.Exists) { error = "Folder not found."; return result; }
            if (Paths.Equals(start.Name, "plugins") && start.Parent != null) start = start.Parent;
            var seen = new HashSet<string>(Paths);
            var prefixes = new [] { "", "vodka", "lmb", "larp", "larp-more-better" };
            foreach (var prefix in prefixes)
            foreach (var suffix in new [] { "", "bin", "bin/vise", "vise" })
            {
                var path = Path.GetFullPath(Path.Combine(start.FullName, prefix, suffix));
                if (!seen.Add(path) || !File.Exists(Path.Combine(path, "vise_core.dll"))) continue;
                try { result.Add(new Installation(path)); }
                catch (Exception e) { error = e.Message; }
            }
            // #87: a chosen folder without VISE in any known place left the window unchanged, as if the pick was ignored.
            if (result.Count == 0 && error == null)
                error = "No VISE found in the chosen folder. Select the folder that contains vise_core.dll and plugins.";
            return result;
        }

        public static List<Installation> Nearby(string folder)
        {
            var start = new DirectoryInfo(folder);
            var found = new List<Installation>();
            string ignored;
            // Do not guess between two adjacent game copies.
            foreach (var baseDir in new [] {start, start.Parent})
            {
                if (baseDir == null || baseDir.Parent == null) continue;
                foreach (var target in Find(baseDir.FullName, out ignored))
                    if (!found.Any(x => Paths.Equals(target.Root, x.Root))) found.Add(target);
            }
            return found;
        }
    }

    public static class Files
    {
        public static void NoLinks(string path)
        {
            while (!String.IsNullOrEmpty(path))
            {
                try
                {
                    if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                        throw new IOException("Choose a real folder without links or junctions. Check " + path);
                }
                catch (FileNotFoundException) { }
                catch (DirectoryNotFoundException) { }
                path = Path.GetDirectoryName(path);
            }
        }

        public static string At(string root, string name)
        {
            string path = Path.GetFullPath(Path.Combine(root, name));
            if (!path.StartsWith(root.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase))
                throw new IOException("Invalid path.");
            NoLinks(path);
            return path;
        }

        public static string Hash(string path)
        {
            using (var stream = File.OpenRead(path))
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
        }

        public static string State(string path)
        {
            if (Directory.Exists(path)) throw new IOException("A folder occupies " + path);
            return File.Exists(path) ? Hash(path) : "-";
        }
    }

    // The compiled resource lists every allowed destination and digest.
    // External files, including any JSON journal, cannot add destinations.
    public sealed class Payload
    {
        public readonly string Root;
        internal readonly Dictionary<string, string> Expected = new Dictionary<string, string>();
        public Payload(string folder)
        {
            Root = Path.GetFullPath(folder).TrimEnd('\\');
            using (var stream = typeof(Payload).Assembly.GetManifestResourceStream("files"))
            using (var reader = new StreamReader(stream))
            {
                string line;
                while ((line = reader.ReadLine()) != null)
                {
                    string key = line.Substring(66);
                    if (!key.StartsWith("editor/") && !key.StartsWith("runtime/"))
                        throw new InvalidDataException("Unknown payload.");
                    Expected.Add(key, line.Substring(0,64));
                }
            }
        }

        public int Verify()
        {
            foreach (var key in Expected.Keys)
                if (Files.State(Files.At(Root, key)) != Expected[key])
                    throw new IOException("Package incomplete or changed. Re-extract the ZIP. Check " + key);
            return Expected.Count;
        }

        internal static string Relative(string key) { return key.Substring(key.IndexOf('/') + 1); }

        public List<string> Select(Installation target, bool upgrade)
        {
            if (upgrade && !target.CanUpgrade)
                throw new IOException("Runtime upgrade unavailable. Refresh the selected installation.");
            if (target.Root.StartsWith(Root + "\\", StringComparison.OrdinalIgnoreCase))
                throw new IOException("Select the game or VISE installation outside the package.");
            var result = new List<string>();
            foreach (string key in Expected.Keys.OrderBy(x=>x,StringComparer.Ordinal))
            {
                string name = Relative(key);
                if (key.StartsWith("runtime/"))
                {
                    if (!upgrade) continue;
                    if (target.IsLmb && name.Equals("plugins/vise-mnk.asi", StringComparison.OrdinalIgnoreCase))
                        continue;
                    // Keep custom input, launcher and optional plugin choices.
                    if (name.StartsWith("plugins/") && !File.Exists(Files.At(target.Root, name))) continue;
                }
                if (Files.State(Files.At(target.Root, name)) != Expected[key]) result.Add(key);
            }
            return result;
        }
    }
}
