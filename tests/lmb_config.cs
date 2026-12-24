// SPDX-License-Identifier: GPL-3.0-or-later
// Run beside Install Modmee.exe against its payload, in disposable directories.
// Every runtime/launcher marker is plain text. The only child is this test.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;
using Modmee.Setup;

class LmbConfigTests
{
    const string Spin="LARP_TTAS_SPINFIX", Sync="LARP_RECOMP_SYNC";
    static Payload payload;
    static int checks;
    static string work;
    static void Check(bool ok,string what)
    {
        if (!ok) throw new Exception(what);
        checks++;
    }
    static void Refuse(Action action,string what)
    {
        try { action(); } catch(IOException) { checks++; return; }
        throw new Exception("Allowed "+what);
    }

    sealed class Fixture
    {
        public string Home, Bin, Vise, Config;
        public Transaction Tx;
        public Fixture(string name,string version,bool direct)
        {
            Home=Path.Combine(work,name);
            Bin=Path.Combine(Home,"bin");
            Vise=direct?Bin:Path.Combine(Bin,"vise");
            Config=Path.Combine(Home,version.Contains("0.7.")?"lmb.toml":"env.ini");
            Directory.CreateDirectory(Path.Combine(Vise,"plugins"));
            Directory.CreateDirectory(Path.Combine(Bin,"mods"));
            foreach (var path in new[]{"larp-launcher.exe","bin/larp.exe",direct?"bin/xinput1_4.dll":"bin/mods/vise_loader.dll"})
                File.WriteAllText(Path.Combine(Home,path),"marker");
            File.WriteAllText(Path.Combine(Bin,"version.json"),"{\"version\":\""+version+"\""+
                (version.Contains("0.7.")?",\"config_schema\":1":"")+"}");
            File.WriteAllText(Path.Combine(Vise,"vise-bundle.json"),
                "{\"platform\":\"windows-x64\",\"version\":\"0.5.2\",\"core_library\":\"vise_core.dll\","+
                "\"schema\":\"vise.bundle_manifest.v1\",\"target_build\":\"1.0.2.1\"}");
            foreach(var file in new[]{"vise_core.dll","plugins/vise-mnk.asi","plugins/custom.asi","plugins/modmee.ini"})
                File.WriteAllText(Path.Combine(Vise,file),"keep");
            Tx=new Transaction(payload,Vise);
        }
        public string[] Snapshot()
        {
            return Directory.GetFiles(Home,"*",SearchOption.AllDirectories).Where(f=>!f.Contains(@"\Modmee-backups\"))
                .OrderBy(f=>f).Select(f=>Files.Hash(f)+f).ToArray();
        }
    }

    // Independent, fixture-only projection of Desktop or legacy launch.ps1.
    // Model a conflicting parent and defaults before reading the active layer.
    static void MockLaunch(Fixture f,string mode,bool expectSync)
    {
        bool toml=mode=="toml";
        var vars=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        vars[Spin]="1";
        bool active=!toml;
        foreach(string raw in File.ReadAllLines(Path.Combine(f.Home,toml?"lmb.toml":"env.ini")))
        {
            string line=raw.Split('#')[0].Trim();
            if (toml) line=line.Split(';')[0].Trim();
            if (toml && line.StartsWith("[")) { active=line.ToLowerInvariant()=="[overrides]"; continue; }
            if (!active || !line.Contains("=")) continue;
            var pair=line.Split(new[]{'='},2);
            string key=pair[0].Trim().Trim('"');
            string value=pair[1].Trim();
            if (toml) value=value.Trim('"','\'');
            vars[key]=value;
        }
        var start=new ProcessStartInfo(typeof(LmbConfigTests).Assembly.Location,"child "+(expectSync?"yes":"no"));
        start.UseShellExecute=false;
        start.CreateNoWindow=true;
        start.WindowStyle=ProcessWindowStyle.Hidden;
        start.EnvironmentVariables.Clear();
        start.EnvironmentVariables["SystemRoot"]=Environment.GetEnvironmentVariable("SystemRoot");
        foreach(var item in vars)
            if (item.Key.Equals(Spin,StringComparison.OrdinalIgnoreCase)||item.Key.Equals(Sync,StringComparison.OrdinalIgnoreCase))
                start.EnvironmentVariables[item.Key]=item.Value;
        using(var child=Process.Start(start))
        {
            Check(child.WaitForExit(15000) && child.ExitCode==0,mode+" child effective lock settings");
        }
        Console.WriteLine("PASS {0} {1} mock child TTAS=0 sync={2}",Path.GetFileName(f.Home),mode,expectSync?"0":"default");
    }

    [STAThread]
    static int Main(string[] args)
    {
        if (args.Length==2 && args[0]=="child")
            return Environment.GetEnvironmentVariable(Spin)=="0" &&
                Environment.GetEnvironmentVariable(Sync)==(args[1]=="yes"?"0":null)?0:1;
        try { Run(); return 0; }
        catch(Exception e) {Console.Error.WriteLine(e); return 1;}
    }
    static void Run()
    {
        work=Directory.CreateDirectory("lmb-check-"+Guid.NewGuid().ToString("N")).FullName;
        payload=new Payload(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"payload"));
        string parent=Environment.GetEnvironmentVariable(Spin);
        foreach(string version in new[]{"v0.6.0","v0.6.3","0.7.0-experimental","0.7.0-hotfix1","0.7.0-hotfix2"})
        foreach(bool direct in new[]{true,false})
        {
            bool toml=version.Contains("0.7.");
            var f=new Fixture(version+(direct?" direct":" nested"),version,direct);
            string original=toml?"[meta]\nschema_version = 1\nprofile = 'unchanged'\n[overrides] # locks\n"+
                "larp_ttas_spinfix = \"1\" ; keep\nLARP_RECOMP = \"lookup,locks\"\n[ui]\nother = 4\n":
                "# keep\r\nOther = hi\r\nlarp_ttas_spinfix = 1  # preserve\r\nLARP_RECOMP_SYNC=on";
            File.WriteAllText(f.Config,original,new UTF8Encoding(!toml));
            File.WriteAllText(Path.Combine(f.Home,toml?"env.ini":"lmb.toml"),"inactive");
            if (!toml)
                foreach(string path in new[]{"launcher.cmd","bin/launcher.ps1","bin/launch.ps1"})
                    File.WriteAllText(Path.Combine(f.Home,path),"marker");
            var prior=f.Snapshot();
            string error;
            var t=Installation.Find(f.Home,out error).Single();
            Check(t.IsLmb && t.Root==f.Vise && t.LmbRoot==f.Home,"root");
            using(var form=new Window(payload,f.Home))
                Check(form.Controls.OfType<Label>().Any(l=>l.Text.Contains(Spin) && l.Text.Contains(Sync)),"notice");
            string backup=f.Tx.Install(direct);
            Check(File.ReadAllText(f.Config)==(toml?original.Replace("[overrides] # locks\n","[overrides] # locks\nLARP_RECOMP_SYNC = \"0\"\n")
                .Replace("\"1\" ; keep","\"0\" ; keep"):original.Replace(" = 1  #"," = 0  #").Replace("SYNC=on","SYNC=0")),"preserved comments and keys");
            Check(File.ReadAllText(Path.Combine(backup,"0.bak"))==original,"original backup");
            Check(File.ReadAllText(Path.Combine(f.Vise,"plugins/vise-mnk.asi"))=="keep","input");
            Check(File.ReadAllText(Path.Combine(f.Home,toml?"env.ini":"lmb.toml"))=="inactive","inactive settings");
            Check(f.Tx.Install(false)==null && f.Tx.Last()==backup,"repeat");
            MockLaunch(f,toml?"toml":"desktop",true);
            if (!toml) MockLaunch(f,"scripts",true);
            f.Tx.Undo(backup);
            Check(prior.SequenceEqual(f.Snapshot()),"exact rollback");
        }
        foreach(string v in new[]{"v0.6.3","0.7.0-experimental"})
        {
            var f=new Fixture("new-"+v,v,true);
            var before=f.Snapshot();
            string first=f.Tx.Install(false);
            MockLaunch(f,v.Contains("0.7")?"toml":"desktop",false);
            string clean=File.ReadAllText(f.Config);
            File.WriteAllText(f.Config,clean.Replace("0","1"));
            using(var form=new Window(payload,f.Home))
                Check(form.Controls.OfType<Button>().Any(b=>b.Text=="Install Modmee" && b.Enabled),"repair button");
            string repair=f.Tx.Install(false);
            Check(File.ReadAllLines(Path.Combine(repair,"installed.txt")).Length==1 && File.ReadAllText(f.Config)==clean,"config-only repair");
            f.Tx.Undo(repair);
            Check(File.ReadAllText(f.Config)==clean.Replace("0","1"),"repair rollback");
            Check(f.Tx.Last()==first,"prior backup selected");
            File.WriteAllText(f.Config,clean);
            string upgrade=f.Tx.Install(true);
            Check(upgrade!=null && File.ReadAllText(f.Config)==clean,"runtime upgrade");
            f.Tx.Undo(upgrade);
            File.Move(Path.Combine(first,"installed.txt"),Path.Combine(first,"pending.txt"));
            Check(f.Tx.Interrupted(),"pending");
            f.Tx.Undo(first);
            Check(before.SequenceEqual(f.Snapshot()),"recover created config");
        }
        var later=new Fixture("launcher-save","0.7.0-hotfix2",true);
        File.WriteAllText(later.Config,"[overrides]");
        var last=later.Tx.Install(false);
        File.AppendAllText(later.Config,"LARP_OTHER = \"1\"\n");
        string edit=Files.Hash(later.Config);
        later.Tx.Undo(last);
        Check(later.Tx.KeptConfig==later.Config && edit==Files.Hash(later.Config) &&
            !File.Exists(Path.Combine(later.Vise,"plugins/modmee.asi")),"keep later edits on uninstall");
        var script=new Fixture("legacy-only","v0.6.3",true);
        File.Move(Path.Combine(script.Home,"larp-launcher.exe"),Path.Combine(script.Home,"disabled"));
        foreach(string p in new[]{"launcher.cmd","bin/launcher.ps1","bin/launch.ps1"})
            File.WriteAllText(Path.Combine(script.Home,p),"marker");
        File.WriteAllText(script.Config,"LARP_RECOMP=all,off,locks\n"+Spin+"=\n");
        script.Tx.Install(true);
        MockLaunch(script,"scripts",true);
        var quoted=new Fixture("quoted","0.7.0-experimental",false);
        File.WriteAllText(quoted.Config,"[Overrides]\n\"LARP_TTAS_SPINFIX\" = '1'\nLARP_RECOMP=\"all,off,lookup\"");
        quoted.Tx.Install(false);
        MockLaunch(quoted,"toml",false);
        var held=new Fixture("held","v0.6.3",true);
        using(File.Open(Path.Combine(held.Home,".launcher-start.lock"),FileMode.CreateNew,FileAccess.Write,FileShare.None))
            Refuse(()=>held.Tx.Install(false),"launcher in progress");
        Check(!File.Exists(held.Config),"held launch lock");
        var forged=new Fixture("journal","v0.6.3",false);
        File.WriteAllText(forged.Config,"# retained");
        string journal=Path.Combine(forged.Tx.Install(false),"installed.txt");
        string manifest=File.ReadAllText(journal);
        File.WriteAllText(journal,manifest.Replace("lmb/env.ini","lmb/other.ini"));
        Refuse(()=>forged.Tx.Undo(forged.Tx.Last()),"arbitrary target");
        File.WriteAllText(journal,manifest.Replace(Files.Hash(forged.Config),new string('1',64)));
        Refuse(()=>forged.Tx.Undo(forged.Tx.Last()),"modified config digest");
        Check(File.Exists(Path.Combine(forged.Vise,"plugins/modmee.asi")),"reject before restore");
        var incomplete=new Fixture("no proxy","v0.6.3",true);
        File.Move(Path.Combine(incomplete.Bin,"xinput1_4.dll"),Path.Combine(incomplete.Bin,"disabled"));
        Refuse(()=>incomplete.Tx.Install(true),"missing proxy");
        var basic=new Fixture("already","v0.6.3",false);
        File.WriteAllText(basic.Config,Spin+"=0\nLARP_RECOMP=all\n"+Sync+"=0");
        var saved=basic.Tx.Install(false);
        Check(!File.ReadAllText(Path.Combine(saved,"installed.txt")).Contains("lmb/"),"compatible override retained");
        MockLaunch(basic,"desktop",true);
        basic.Tx.Undo(saved);
        var append=new Fixture("append","0.7.0-hotfix2",true);
        File.WriteAllText(append.Config,"[meta]\nschema_version = 1\n[ui]\nname = 'a;#b'");
        append.Tx.Install(false);
        Check(File.ReadAllText(append.Config).EndsWith("\n[overrides]\n"+Spin+" = \"0\"\n"),"append new section");
        MockLaunch(append,"toml",false);
        var bad=new Fixture("failure","v0.6.3",false);
        File.WriteAllText(bad.Config,"# retained");
        File.WriteAllText(Path.Combine(bad.Vise,"plugins/modmee_core"),"block");
        var baseline=bad.Snapshot();
        Refuse(()=>bad.Tx.Install(false),"blocked editor");
        Check(bad.Snapshot().SequenceEqual(baseline) && bad.Tx.Last()==null,"config rollback after editor failure");
        var ambiguous=new Fixture("ambiguous","0.7.0-experimental",true);
        foreach(string contents in new[]{"[overrides]\n[Overrides]", "[overrides]\n"+Spin+"=1\nlarp_ttas_spinfix=0",
            "[meta]\nschema_version = 2","[overrides]\nmalformed","[overrides]\nLARP_RECOMP_SYNC=\"maybe\""})
        {
            File.WriteAllText(ambiguous.Config,contents);
            Refuse(()=>ambiguous.Tx.Install(true),"unsafe configuration");
            Check(File.ReadAllText(ambiguous.Config)==contents && ambiguous.Tx.Last()==null,"unchanged on conflict");
        }
        var migration=new Fixture("migration","0.7.0-hotfix2",false);
        File.WriteAllText(Path.Combine(migration.Home,"options.ini"),"legacy");
        Refuse(()=>migration.Tx.Install(false),"skip migration");
        Check(!File.Exists(migration.Config),"no shadow configuration");
        var dual=new Fixture("dual","v0.6.3",false);
        File.WriteAllText(Path.Combine(dual.Bin,"vise_core.dll"),"second");
        Refuse(()=>dual.Tx.Install(false),"ambiguous roots");
        var mixed=new Fixture("mixed","0.7.0-hotfix1",false);
        File.WriteAllText(Path.Combine(mixed.Home,"launcher.cmd"),"legacy");
        Refuse(()=>mixed.Tx.Install(false),"mixed version");
        foreach(string flavor in new[]{"other","unknown","no-launcher"})
        {
            var f=new Fixture(flavor,flavor=="unknown"?"v0.8.0":"v0.6.3",true);
            if (flavor=="other") File.WriteAllText(Path.Combine(f.Home,"vodka.exe"),"marker");
            if (flavor=="no-launcher") File.Move(Path.Combine(f.Home,"larp-launcher.exe"),Path.Combine(f.Home,"removed"));
            File.WriteAllText(f.Config,Spin+"=1");
            f.Tx.Install(false);
            Check(File.ReadAllText(f.Config)==Spin+"=1","untouched "+flavor);
        }
        Check(parent==Environment.GetEnvironmentVariable(Spin),"parent untouched");
        Console.WriteLine("PASS {0} LMB config checks",checks);
    }
}
