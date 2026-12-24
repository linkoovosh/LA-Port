// Offline fixture-only checks. Compiled alongside Installation.cs, with
// the package manifest embedded under "files". No game binaries executed.
using System;
using System.IO;
using System.Linq;
using Modmee.Setup;
class LmbLayout {
    static int errors=0;
    static void Check(bool ok,string label){
        Console.WriteLine((ok?"PASS ":"FAIL ")+label);
        if(!ok)errors++;
    }
    static int Main(string[] args){
        var files=new Payload(args[0]);
        files.Verify();
        foreach(var fixture in new[]{"lmb051","lmb053"}){
            var folder=Path.GetFullPath(Path.Combine(args[1],fixture));
            var bin=Path.Combine(folder,"bin");
            var root=Path.Combine(bin,"vise");
            var plugins=Path.Combine(root,"plugins");
            var loader=Path.Combine(bin,"mods","vise_loader.dll");
            var input=Path.Combine(plugins,"vise-mnk.asi");
            string error;
            var t=Installation.Find(folder,out error).Single();
            Check(t.IsLmb && t.Root==root && t.VersionText=="0.3.1" && t.CanUpgrade,fixture+" root");
            foreach(string dir in new[]{bin,root,plugins})
                Check(Installation.Find(dir,out error).Single().Root==root,fixture+" nested picker");
            var editor=files.Select(t,false);
            Check(editor.Count==13 && editor.All(k=>k.StartsWith("editor/plugins/")) &&
                editor.Contains("editor/plugins/modmee.asi") &&
                editor.Contains("editor/plugins/modmee_core/modmee_core.dll") &&
                editor.Contains("editor/plugins/modmee_core/modmee_garment.exe") &&
                editor.Contains("editor/plugins/modmee_core/modmee_online.exe") &&
                editor.Contains("editor/plugins/modmee_core/additem-hosts.txt") &&
                editor.Contains("editor/plugins/modmee_language.ko-KR.tsv"),fixture+" F5 destinations");
            Check(File.Exists(loader)&&File.Exists(Path.Combine(plugins,"vise-menu.asi")),fixture+" loader and menu");
            if(File.Exists(input))throw new IOException("expected stock fixture");
            var custom=Path.Combine(args[2],"custom-"+fixture);
            var customRoot=Path.Combine(custom,@"bin\vise");
            var customPlugins=Path.Combine(customRoot,"plugins");
            Directory.CreateDirectory(customPlugins);
            Directory.CreateDirectory(Path.Combine(custom,@"bin\mods"));
            File.Copy(loader,Path.Combine(custom,@"bin\mods\vise_loader.dll"));
            foreach(var n in new[]{"vise_core.dll","vise-bundle.json"})
                File.Copy(Path.Combine(root,n),Path.Combine(customRoot,n));
            File.WriteAllText(Path.Combine(customPlugins,"vise-mnk.asi"),"fixture-only input");
            t=new Installation(customRoot);
            var changes=files.Select(t,true);
            Check(!changes.Any(k=>k.Contains("vise-mnk")||k.Contains("xinput")||k.EndsWith(".ini")||
                k.Contains("vise_loader")),fixture+" preserve input, loader and config");
            var broken=Path.Combine(args[2],fixture);
            var brokenRoot=Path.Combine(broken,@"bin\vise");
            Directory.CreateDirectory(Path.Combine(brokenRoot,"plugins"));
            foreach(var n in new[]{"vise_core.dll","vise-bundle.json"})
                File.Copy(Path.Combine(root,n),Path.Combine(brokenRoot,n));
            File.WriteAllText(Path.Combine(broken,"launcher.cmd"),"fixture marker");
            Check(Installation.Find(broken,out error).Count==0 && !String.IsNullOrEmpty(error),fixture+" reject missing loader");
        }
        return errors==0?0:1;
    }
}
