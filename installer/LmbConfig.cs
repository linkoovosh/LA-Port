// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Modmee.Setup
{
    // Both ordinary Desktop launches and 0.6's script route read the
    // installation's settings before starting the engine. Never set a user
    // or machine variable, replace a launcher or run a discovered executable.
    internal sealed class LmbConfig
    {
        const string Spin = "LARP_TTAS_SPINFIX", Sync = "LARP_RECOMP_SYNC", Master = "LARP_RECOMP";
        const string Ini = "lmb/env.ini", Toml = "lmb/lmb.toml";
        static readonly UTF8Encoding Utf8 = new UTF8Encoding(false,true);
        internal string Key, Dest, Old, Next, Notice;
        internal byte[] Bytes;
        internal bool Changed { get { return Bytes != null && Next != Old; } }

        static string Digest(byte[] data)
        {
            using (var sha=SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(data)).Replace("-","").ToLowerInvariant();
        }

        static byte[] Read(string path, int limit)
        {
            if (new FileInfo(path).Length > limit) throw new IOException("Oversized file. Check "+path);
            return File.ReadAllBytes(path);
        }

        internal static bool Managed(string key) { return key==Ini || key==Toml; }

        internal static LmbConfig Inspect(Installation target)
        {
            var plan=new LmbConfig();
            if (!target.IsLmb) return plan;
            string home=target.LmbRoot;
            plan.Notice="LMB layout or version not supported for lock settings. No launcher changes. See START HERE.";
            if (home==null) return plan;
            string version=Files.At(home,"bin/version.json");
            if (!File.Exists(version) || File.Exists(Files.At(home,"launcher-manifest.json"))) return plan;
            string json=Utf8.GetString(Read(version,8192)).TrimStart((char)0xfeff);
            Dictionary<string,object> meta;
            try { meta=new JavaScriptSerializer().Deserialize<Dictionary<string,object>>(json); }
            catch (ArgumentException) { throw new IOException("Cannot read LMB bin/version.json."); }
            catch (InvalidOperationException) { throw new IOException("Cannot read LMB bin/version.json."); }
            object raw;
            if (meta==null || !meta.TryGetValue("version",out raw) || !(raw is string) ||
                Regex.Matches(json, @"""version""\s*:").Count!=1) return plan;
            string v=(string)raw;
            if (v.StartsWith("v",StringComparison.Ordinal)) v=v.Substring(1);
            bool toml=Regex.IsMatch(v,@"^0\.7\.0-(experimental|hotfix[12])\z");
            if (!toml && v!="0.6.0" && v!="0.6.3") return plan;
            string bin=Files.At(home,"bin");
            bool direct=String.Equals(bin,target.Root,StringComparison.OrdinalIgnoreCase);
            if (File.Exists(Files.At(bin,direct?"vise/vise_core.dll":"vise_core.dll")) ||
                File.Exists(Files.At(home,"vise_core.dll")))
                throw new IOException("Multiple VISE roots in this runner. Resolve the active VISE installation first.");
            if (direct && !File.Exists(Files.At(bin,"xinput1_4.dll")))
                throw new IOException(@"Restore the active VISE proxy in bin\xinput1_4.dll first.");
            if (toml && (!meta.TryGetValue("config_schema",out raw) || !Object.Equals(raw,1) ||
                Regex.Matches(json, @"""config_schema""\s*:").Count!=1 ||
                !File.Exists(Files.At(home,"larp-launcher.exe")) || File.Exists(Files.At(home,"launcher.cmd"))))
                throw new IOException("Mixed LMB launcher or unknown schema. Check bin/version.json and use a clean 0.7 folder.");

            plan.Key=toml?Toml:Ini;
            plan.Dest=Files.At(home,Payload.Relative(plan.Key));
            if (File.Exists(plan.Dest) && new FileInfo(plan.Dest).Length > (4<<20))
                throw new IOException("LMB settings too large.");
            plan.Old=Files.State(plan.Dest);
            if (toml && plan.Old=="-")
            {
                // An existing TOML suppresses LMB's one-time migration. Never
                // preempt it when any legacy settings could be imported.
                if (new[]{"game-dir.txt","options.ini","bindings.ini","env.ini"}.Any(n=>File.Exists(Files.At(home,n))) ||
                    Directory.Exists(Files.At(home,"data")) || File.Exists(Path.Combine(home,"..","game-dir.txt")))
                    throw new IOException("Finish LMB setup or migration first. Close the launcher and retry with lmb.toml present.");
            }
            byte[] original=plan.Old=="-"?new byte[0]:Read(plan.Dest,4<<20);
            if (plan.Old!="-" && Digest(original)!=plan.Old) throw new IOException("LMB settings changed. Refresh.");
            bool sync;
            plan.Bytes=Rewrite(original,toml,out sync);
            plan.Next=Digest(plan.Bytes);
            plan.Notice=plan.Changed ?
                "Close LMB. Setup will back up settings and set "+Spin+"=0"+(sync?" and "+Sync+"=0":"")+" in "+plan.Dest+
                ". This replaces conflicting values and may affect performance." :
                "LMB lock settings already compatible in "+Path.GetFileName(plan.Dest)+".";
            return plan;
        }

        // Journal strings never become paths. Reconstruct the exact permitted
        // edit from the backup before trusting its digest during recovery.
        internal static string RestorePath(Installation target,string key,string saved,string old,string next)
        {
            if (!Managed(key) || target.LmbRoot==null) throw new IOException("Restore the original LMB layout before recovery.");
            bool sync;
            byte[] source=old=="-"?new byte[0]:Read(saved,4<<20);
            if (Digest(Rewrite(source,key==Toml,out sync))!=next || old==next)
                throw new IOException("Unexpected LMB backup entry.");
            return Files.At(target.LmbRoot,Payload.Relative(key));
        }

        // LMB uses a line-based TOML dialect with # and ; comments. In
        // 0.6 env.ini only # is a comment, even after a quoted value.
        static int End(string line,bool toml)
        {
            if (!toml) { int hash=line.IndexOf('#'); return hash<0?line.Length:hash; }
            char quote='\0';
            for (int i=0;i<line.Length;i++)
            {
                char c=line[i];
                if (quote!='\0')
                {
                    if (quote=='"' && c=='\\') i++;
                    else if (c==quote) quote='\0';
                }
                else if (c=='#'||c==';') return i;
                else if (c=='"'||c=='\'') quote=c;
            }
            if (quote!='\0') throw new IOException("Check lmb.toml for an unfinished string.");
            return line.Length;
        }

        static byte[] Rewrite(byte[] original,bool toml,out bool sync)
        {
            string text=Utf8.GetString(original);
            string bom=text.StartsWith("\uFEFF",StringComparison.Ordinal)?"\uFEFF":"";
            text=text.Substring(bom.Length);
            if (text.IndexOf('\0')>=0 || Regex.IsMatch(text,@"\r(?!\n)") || (toml && bom.Length!=0))
                throw new IOException("Unsupported LMB encoding. Use UTF-8 without BOM and CRLF or LF.");
            string newline=text.Contains("\r\n")?"\r\n":"\n";
            var lines=Regex.Split(text,"(?<=\n)").ToList();
            string section="";
            int insert=-1;
            var index=new Dictionary<string,int>();
            var values=new Dictionary<string,string>();
            for (int i=0;i<lines.Count;i++)
            {
                string line=lines[i];
                string body=line.Substring(0,End(line,toml)).Trim();
                if (body.Length==0 || (!toml && body.StartsWith(";"))) continue;
                if (toml && body.StartsWith("["))
                {
                    if (!Regex.IsMatch(body,@"^\[[^\[\]]+\]$"))
                        throw new IOException("Check lmb.toml section headers.");
                    section=body.Substring(1,body.Length-2).Trim().ToLowerInvariant();
                    if (section=="overrides")
                    {
                        if (insert!=-1) throw new IOException("Merge duplicate [overrides] sections in lmb.toml first.");
                        insert=i+1;
                    }
                    continue;
                }
                int equal=body.IndexOf('=');
                if (equal<=0) throw new IOException("Invalid LMB setting at line "+(i+1)+". Check the launcher config.");
                string key=body.Substring(0,equal).Trim();
                if (toml && section=="overrides" && (key.StartsWith("\"") || key.StartsWith("'")))
                {
                    if (key.Length<2 || key[key.Length-1]!=key[0])
                        throw new IOException("Invalid quoted LMB override name.");
                    key=key.Substring(1,key.Length-2).Trim();
                }
                key=key.ToUpperInvariant();
                string value=body.Substring(equal+1).Trim();
                if (toml && section=="meta" && key=="SCHEMA_VERSION" && value!="1")
                    throw new IOException("Unsupported lmb.toml schema.");
                if (toml && section!="overrides") continue;
                if (key!=Master && key!=Spin && key!=Sync) continue;
                if (index.ContainsKey(key)) throw new IOException("Resolve duplicate "+key+" settings before installing.");
                if (toml && (value.Length==0 || value.Contains("\\") || value.StartsWith("[") ||
                    value.StartsWith("{") || (value.StartsWith("\"") && !value.EndsWith("\"")) ||
                    (value.StartsWith("'") && !value.EndsWith("'"))))
                    throw new IOException("Use simple values for LMB lock settings.");
                index[key]=i;
                values[key]=toml?value.Trim('"','\'').Trim():value;
            }
            // Per-module sync overrides the master. Preserve every other module.
            sync=false;
            if (values.ContainsKey(Master))
                foreach (string word in Regex.Split(values[Master].ToLowerInvariant(),"[,; ]+"))
                {
                    if (Regex.IsMatch(word,"^(1|2|on|all|true|sync|locks)$")) sync=true;
                    if (Regex.IsMatch(word,"^(0|off|false|none)$")) sync=false;
                }
            if (values.ContainsKey(Sync))
            {
                string setting=values[Sync].ToLowerInvariant();
                if (Regex.IsMatch(setting,"^(1|on|true|yes)$")) sync=true;
                else if (Regex.IsMatch(setting,"^(0|off|false|no)$")) sync=false;
                else if (setting.Length>0) throw new IOException("Check LARP_RECOMP_SYNC. Use 0 or 1.");
            }
            string add="";
            foreach (string key in sync?new[]{Spin,Sync}:new[]{Spin})
            {
                string zero=toml?"\"0\"":"0";
                if (!index.ContainsKey(key)) { add+=key+(toml?" = ":"=")+zero+newline; continue; }
                int i=index[key];
                string line=lines[i];
                int first=line.IndexOf('=')+1, last=End(line,toml);
                while (first<last && (line[first]==' '||line[first]=='\t')) first++;
                while (last>first && Char.IsWhiteSpace(line[last-1])) last--;
                if (!toml && line.Substring(first,last-first).Contains(";"))
                    throw new IOException("Use # for env.ini comments on lock settings.");
                lines[i]=line.Substring(0,first)+zero+line.Substring(last);
            }
            if (add.Length>0)
            {
                if (insert<0) { insert=lines.Count; if (toml) add="[overrides]"+newline+add; }
                if (insert>0 && lines[insert-1].Length>0 && !lines[insert-1].EndsWith("\n")) add=newline+add;
                lines.Insert(insert,add);
            }
            byte[] updated=Utf8.GetBytes(bom+String.Concat(lines));
            if (updated.Length>(4<<20)) throw new IOException("LMB settings too large.");
            return updated;
        }
    }
}
