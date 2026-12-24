// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Modmee.Setup
{
    public sealed class Transaction
    {
        readonly Payload payload;
        readonly string root, history;
        public Transaction(Payload package, string target)
        {
            payload = package;
            root = new Installation(target).Root;
            history = Files.At(root, "Modmee-backups");
        }

        public string Last()
        {
            if (!Directory.Exists(history)) return null;
            foreach (var dir in Directory.GetDirectories(history).OrderByDescending(x=>x,StringComparer.Ordinal))
            {
                if (!Regex.IsMatch(Path.GetFileName(dir), @"^\d{21}-[a-f0-9]{32}$")) continue;
                if (File.Exists(Files.At(dir, "pending.txt")) || File.Exists(Files.At(dir,"installed.txt")))
                    return dir;
            }
            return null;
        }

        public bool Interrupted()
        {
            string dir = Last();
            return dir != null && File.Exists(Files.At(dir, "pending.txt"));
        }

        // One writer per installation. Never lock or edit a different runner.
        FileStream Writer()
        {
            Directory.CreateDirectory(history);
            return new FileStream(Files.At(history, "writer.lock"), FileMode.OpenOrCreate,
                FileAccess.Write, FileShare.None, 1, FileOptions.DeleteOnClose);
        }

        static void Closed(string path)
        {
            if (!File.Exists(path)) return;
            using (File.Open(path, FileMode.Open, FileAccess.Read, FileShare.None)) { }
        }

        sealed class Entry
        {
            public string Key, Old, Next, Dest, Fresh, Saved;
        }

        Entry Make(string dir, string key, int i)
        {
            bool config=LmbConfig.Managed(key);
            if (!config && !payload.Expected.ContainsKey(key)) throw new IOException("Backup belongs to another package.");
            return new Entry { Key=key, Dest=config?null:Files.At(root, Payload.Relative(key)),
                Next=config?null:payload.Expected[key],
                Saved=Files.At(dir, i+".bak"), Fresh=Files.At(dir, i+".new") };
        }

        public string Install(bool upgrade)
        {
            return Install(upgrade,LmbConfig.Inspect(new Installation(root)));
        }

        internal string Install(bool upgrade,LmbConfig approved)
        {
            payload.Verify();
            using (Writer())
            {
                if (Interrupted()) throw new IOException("Recover the interrupted installation first.");
                Closed(Files.At(root, "vise_core.dll"));
                var target = new Installation(root);
                var keys = payload.Select(target, upgrade);
                var config=LmbConfig.Inspect(target);
                if (config.Dest!=null) Closed(Files.At(target.LmbRoot,".launcher-start.lock"));
                if (config.Dest!=approved.Dest || config.Old!=approved.Old || config.Next!=approved.Next)
                    throw new IOException("LMB settings changed. Review the destination again.");
                if (keys.Count == 0 && !config.Changed) return null;
                string id = DateTime.UtcNow.ToString("yyyyMMddHHmmssfffffff", System.Globalization.CultureInfo.InvariantCulture)
                    + "-" + Guid.NewGuid().ToString("N");
                string dir = Files.At(history, id);
                var rows = new List<Entry>();
                if (config.Changed)
                {
                    var settings=Make(dir,config.Key,0);
                    settings.Dest=config.Dest;
                    settings.Old=config.Old;
                    settings.Next=config.Next;
                    Closed(settings.Dest);
                    rows.Add(settings);
                }
                foreach (string key in keys)
                {
                    var row = Make(dir, key, rows.Count);
                    Closed(row.Dest);
                    row.Old = Files.State(row.Dest);
                    rows.Add(row);
                }
                Directory.CreateDirectory(dir);
                // All copies and original hashes must be ready before replacing the first file.
                foreach (var row in rows)
                {
                    if (LmbConfig.Managed(row.Key)) File.WriteAllBytes(row.Fresh,config.Bytes);
                    else File.Copy(Files.At(payload.Root, row.Key), row.Fresh);
                    if (Files.Hash(row.Fresh) != row.Next) throw new IOException("Package changed.");
                    if (row.Old == "-") continue;
                    File.Copy(row.Dest, row.Saved);
                    if (Files.Hash(row.Saved) != row.Old) throw new IOException("File changed during backup.");
                }
                var pending = Files.At(dir,"pending.txt");
                var manifest = rows.Select(r=>r.Key+" "+r.Old+" "+r.Next).ToArray();
                File.WriteAllLines(Files.At(dir,"writing.txt"), manifest, Encoding.UTF8);
                File.Move(Files.At(dir,"writing.txt"), pending);
                try
                {
                    foreach (var row in rows)
                    {
                        Directory.CreateDirectory(Path.GetDirectoryName(row.Dest));
                        Files.NoLinks(row.Dest);
                        if (Files.State(row.Dest) != row.Old) throw new IOException("File changed: "+row.Dest);
                        if (row.Old == "-") File.Move(row.Fresh, row.Dest);
                        else File.Replace(row.Fresh, row.Dest, null);
                        if (Files.Hash(row.Dest) != row.Next) throw new IOException("Write failed: "+row.Dest);
                    }
                    File.Move(pending, Files.At(dir,"installed.txt"));
                    return dir;
                }
                catch (Exception failure)
                {
                    try { Restore(dir); }
                    catch (Exception rollback)
                    {
                        throw new IOException("Install stopped. Close the game and use Recover. "+failure.Message+
                            "\n"+rollback.Message+"\nBackup: "+dir);
                    }
                    throw new IOException("Rolled back the failed install. "+failure.Message);
                }
            }
        }

        // LMB may reserialize lmb.toml on first launch. A later edit must
        // neither be overwritten nor prevent uninstalling the editor.
        public string KeptConfig { get; private set; }

        public void Undo(string expected)
        {
            using (Writer())
            {
                string dir = Last();
                if (dir == null || !String.Equals(dir, expected, StringComparison.OrdinalIgnoreCase))
                    throw new IOException("Backup changed. Refresh the installation.");
                Closed(Files.At(root,"vise_core.dll"));
                KeptConfig=null;
                Restore(dir,true);
            }
        }

        void Restore(string dir,bool undo=false)
        {
            string journal = Files.At(dir, "pending.txt");
            if (!File.Exists(journal)) journal = Files.At(dir, "installed.txt");
            if (new FileInfo(journal).Length > 32768) throw new IOException("Invalid journal.");
            var rows = new List<Entry>();
            foreach (var line in File.ReadAllLines(journal))
            {
                var parts = line.Split(' ');
                if (parts.Length != 3 || !Regex.IsMatch(parts[1], "^(-|[0-9a-f]{64})$") ||
                    rows.Any(r=>r.Key==parts[0])) throw new IOException("Invalid backup entry.");
                var row = Make(dir, parts[0], rows.Count);
                if (LmbConfig.Managed(row.Key))
                {
                    if (rows.Count!=0) throw new IOException("Unexpected LMB journal entry.");
                    row.Dest=LmbConfig.RestorePath(new Installation(root),row.Key,row.Saved,parts[1],parts[2]);
                    row.Next=parts[2];
                }
                if (row.Next != parts[2])
                    throw new IOException("Use the original version of the installer to undo these files.");
                row.Old = parts[1];
                if (row.Old != "-" && Files.State(row.Saved) != row.Old)
                    throw new IOException("Original backup missing or changed: "+row.Saved);
                string current = Files.State(row.Dest);
                if (current != row.Old)
                {
                    if (current != parts[2])
                    {
                        if (!undo || !LmbConfig.Managed(row.Key))
                            throw new IOException("A newer edit is present. Kept "+row.Dest);
                        KeptConfig=row.Dest;
                    }
                    else Closed(row.Dest);
                }
                rows.Add(row);
            }
            if (rows.Count == 0) throw new IOException("Empty backup journal.");
            if (Path.GetFileName(journal) == "installed.txt")
            {
                string pending = Files.At(dir,"pending.txt");
                File.Move(journal,pending);
                journal = pending;
            }
            rows.Reverse();
            foreach (var row in rows)
            {
                if (undo && row.Dest==KeptConfig) continue;
                Files.NoLinks(row.Dest);
                var current = Files.State(row.Dest);
                if (current == row.Old) continue;
                if (current != row.Next) throw new IOException("File changed. Kept "+row.Dest);
                if (row.Old == "-")
                {
                    // Keep files added by this installation in the backup instead of deleting them.
                    File.Move(row.Dest, Files.At(dir, Guid.NewGuid().ToString("N")+".removed"));
                }
                else
                {
                    var temp = Files.At(dir,Guid.NewGuid().ToString("N")+".restore");
                    File.Copy(row.Saved,temp);
                    if (Files.Hash(temp) != row.Old) throw new IOException("Backup changed.");
                    File.Replace(temp,row.Dest,null);
                }
                if (Files.State(row.Dest) != row.Old) throw new IOException("Restore failed. Retry recovery.");
            }
            File.Move(journal,Files.At(dir,"restored.txt"));
        }
    }
}
