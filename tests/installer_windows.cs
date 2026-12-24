// SPDX-License-Identifier: GPL-3.0-or-later
// Run in a disposable working directory. No installed game is required or launched.
using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;
using Modmee.Setup;

class InstallerTests
{
    static int checks;
    static string fixtures, work;
    static Payload files;

    static void Expect(bool ok, string label)
    {
        if (!ok) throw new Exception(label);
        checks++;
    }

    static void Reject(Action operation, string label)
    {
        try { operation(); }
        catch (IOException) { checks++; return; }
        throw new Exception("Allowed " + label);
    }

    static string Copy(string id, string source)
    {
        string dest = Path.Combine(work,id);
        Directory.CreateDirectory(dest);
        foreach(var f in Directory.GetFiles(source,"*",SearchOption.AllDirectories))
        {
            var target=Path.Combine(dest,f.Substring(source.Length+1));
            Directory.CreateDirectory(Path.GetDirectoryName(target));
            File.Copy(f,target);
        }
        return dest;
    }

    static string Fresh(string name, string layout)
    {
        return Copy(name,Path.Combine(fixtures,layout));
    }

    static string[] Snapshot(string root)
    {
        return Directory.GetFiles(root,"*",SearchOption.AllDirectories)
            .Where(f=>!f.Contains(@"\Modmee-backups\"))
            .OrderBy(f=>f,StringComparer.Ordinal).Select(f=>Files.Hash(f)+" "+f).ToArray();
    }

    static void Preview(string folder)
    {
        using(var form=new Window(files,folder))
        using(var bitmap=new Bitmap(form.Width,form.Height))
        {
            Expect(form.Controls.OfType<Button>().Any(b=>b.Enabled && b.Text=="Install Modmee"),"install button");
            Expect(!form.Controls.OfType<CheckBox>().Single().Checked,"no default change to VISE");
            Expect(form.Controls.OfType<TextBox>().Single().Text==Path.Combine(folder,@"bin\vise"),"destination text");
            var handle=form.Handle;
            foreach(Control control in form.Controls) handle=control.Handle;
            form.PerformLayout();
            form.DrawToBitmap(bitmap,new Rectangle(Point.Empty,form.Size));
            bitmap.Save(Path.Combine(work,"preview.png"),System.Drawing.Imaging.ImageFormat.Png);
            var button=Enumerable.Range(0,bitmap.Width/5).SelectMany(x=>Enumerable.Range(0,bitmap.Height/5)
                .Select(y=>bitmap.GetPixel(x*5,y*5))).Count(pixel=>pixel.G>220 && pixel.R<140);
            Expect(handle!=IntPtr.Zero && button>120,"installer did not paint");
        }
    }

    static void Exercise(string location,string label,string version,bool update)
    {
        string error;
        var target=Installation.Find(location,out error).Single();
        string dir=target.Root;
        Expect(target.Kind==label && target.VersionText==version, "wrong target: "+target);
        Expect(Installation.Find(Path.Combine(dir,"plugins"),out error).Single().Root==dir,"plugins picker");
        Expect(target.CanUpgrade==update,"upgrade offer");
        var p=Path.Combine(dir,"plugins");
        foreach (string file in new[]{"modmee.ini","modmee_character_2.asi","modmee.asi","profile.txt","modmee_people.txt"})
            File.WriteAllText(Path.Combine(p,file),"existing");
        var original=Snapshot(location);
        string core=Files.Hash(Path.Combine(dir,"vise_core.dll"));
        var tx=new Transaction(files,dir);
        string first=tx.Install(false);
        Expect(first!=null && tx.Last()==first,"backup");
        Expect(files.Select(target,false).Count==0,"editor files");
        Expect(tx.Install(false)==null && tx.Last()==first,"reinstall");
        Expect(Files.Hash(Path.Combine(dir,"vise_core.dll"))==core,"editor upgrade by default");
        if (update)
        {
            var before=Snapshot(location);
            string second=tx.Install(true);
            var changed=new Installation(dir);
            Expect(changed.VersionText==Installation.Upgrade && !changed.CanUpgrade,"runtime version");
            Expect(files.Select(changed,false).Count==0,"upgrade changed editor");
            Expect(!target.IsLmb || !File.Exists(Path.Combine(dir,"xinput1_4.dll")),"proxy added");
            Expect(!target.IsLmb || !File.Exists(Path.Combine(p,"vise-mnk.asi")),"mouse plugin added");
            var upgraded=Snapshot(location);
            Expect(original.Where(s=>s.EndsWith(".ini")||s.EndsWith("launcher.cmd")||s.EndsWith("vise_loader.dll")||
                s.EndsWith("xinput1_4.dll")||s.EndsWith("modmee_character_2.asi")||s.EndsWith("profile.txt"))
                .All(s=>upgraded.Contains(s)),"user or launcher files changed");
            Reject(()=>tx.Install(true),"duplicate upgrade");
            tx.Undo(second);
            Expect(Snapshot(location).SequenceEqual(before),"upgrade rollback");
        }
        else Reject(()=>tx.Install(true),"downgrade");
        tx.Undo(first);
        Expect(Snapshot(location).SequenceEqual(original),"restore exact original");
        Console.WriteLine("PASS "+label+" "+version+" editor, repeat, upgrade policy and rollback");
    }

    [STAThread]
    static int Main(string[] args)
    {
        try { Run(args); return 0; }
        catch (Exception e) { Console.Error.WriteLine(e); return 1; }
    }

    static void ShapeChecks()
    {
        string root=Path.Combine(work,"shape test"), src=Path.Combine(work,"preset.json");
        string good=@"{""schema_version"":1,""name"":""Runner"",""gender"":""female"",""morphs"":{""gcweightbelly"":-0.35,""gcmuscleback"":2,""other"":1},""bones"":{""test"":1}}";
        File.WriteAllText(src,good);
        var path=ShapeFiles.Import(root,src);
        Expect(Path.GetDirectoryName(path)==Path.Combine(root,@"plugins\modmee_shapes\female"),"female directory");
        Expect(File.ReadAllBytes(path).SequenceEqual(System.Text.Encoding.UTF8.GetBytes(
            "Modmee shape 1 female\nRunner\ngcmuscleback 1.5\ngcweightbelly -0.35\nend\n")),"normalized shared sliders");
        Expect(ShapeFiles.Import(root,src)==path,"deduplicate");
        File.WriteAllText(path,"custom");
        Reject(()=>ShapeFiles.Import(root,src),"overwrite edited shape");
        Expect(File.ReadAllText(path)=="custom","preserve edited shape");
        File.WriteAllText(src,good.Replace("female","male").Replace("gcmuscleback","gcbreasts"));
        string male=ShapeFiles.Import(root,src);
        Expect(File.ReadAllText(male)=="Modmee shape 1 male\nRunner\ngcweightbelly -0.35\nend\n","male controls");
        foreach (var bad in new [] {good.Replace(":1,",":2,"),good.Replace("female","../parent"),
            good.Replace("Runner",@"Line\nBreak"),good.Replace("-0.35","true"),good.Replace("-0.35","\"1\""),
            good.Replace("gcmuscleback","other1").Replace("gcweightbelly","other2"),"{",new string(' ',65537)}) {
            File.WriteAllText(src,bad);
            Reject(()=>ShapeFiles.Import(root,src),"invalid shape");
        }
        Expect(Directory.GetFiles(root,"*",SearchOption.AllDirectories).Length==2,"no partial imports");
        string rich=good.Replace(@"""bones"":{""test"":1}",
            @"""normal_tier"":""ripped"",""bones"":{""waist_bone_scale"":0.23,""butt_bone_scale"":1.1,""thigh_bone_scale"":2,""calf_bone_scale"":1.04,""breast_bone_scale"":1.03},""details"":{""stretchmarks"":0.4,""cellulite"":0.6,""tanlines"":0.7}");
        File.WriteAllText(src,rich);
        var full=File.ReadAllText(ShapeFiles.Import(root,src));
        Expect(full.Contains("@10 6\n@0 75\n@1 110\n@2 110\n@3 135\n@4 135\n@5 104\n@6 104\n@7 103\n@8 103\n"),"tier, all bone pairs and clamps");
        Expect(full.Contains("@11 40\n@12 60\n@13 70\nend\n"),"skin details");
        File.WriteAllText(src,rich.Replace("female","male"));
        var jason=File.ReadAllText(ShapeFiles.Import(root,src));
        Expect(jason.Contains("@10 4\n") && !jason.Contains("@7 ") && !jason.Contains("@8 "),"Jason definition and bone limits");
        File.WriteAllText(src,rich.Replace("0.23","true"));
        Reject(()=>ShapeFiles.Import(root,src),"invalid bone type");
        File.WriteAllText(src,rich.Replace("0.6","false"));
        Reject(()=>ShapeFiles.Import(root,src),"invalid detail type");
        File.WriteAllText(src,rich.Replace("0.7","2"));
        Expect(File.ReadAllText(ShapeFiles.Import(root,src)).Contains("@13 100\n"),"bounded detail");
        File.WriteAllText(src,rich.Replace(@"""tanlines"":0.7",@"""tanlines"":0.7,""tanlines_style"":""off"""));
        Expect(File.ReadAllText(ShapeFiles.Import(root,src)).Contains("@13 0\n"),"disabled tan style");
        Console.WriteLine("PASS shape schema, gender, deduplication, partial data, limits, malformed input and existing files");
    }

    static void Run(string[] args)
    {
        fixtures=Path.GetFullPath(args[0]);
        work=Path.Combine(Directory.GetCurrentDirectory(),"setup-"+Guid.NewGuid().ToString("N").Substring(0,6));
        Directory.CreateDirectory(work);
        string data=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"payload");
        files=new Payload(data);
        Expect(files.Verify()==25,"payload count");
        ShapeChecks();
        var channel=System.Net.WebExceptionStatus.SecureChannelFailure;
        var trust=System.Net.WebExceptionStatus.TrustFailure;
        Expect(Pictures.FirstAttempt((System.Net.SecurityProtocolType)0)==0,"keep system TLS defaults");
        Expect(Pictures.FirstAttempt(System.Net.SecurityProtocolType.Tls)==1,"legacy host must start at TLS 1.2");
        Expect(Pictures.FirstAttempt(System.Net.SecurityProtocolType.Tls12)==1,"do not repeat TLS 1.2");
        Expect(Pictures.RetryTls(channel,0),"fallback to TLS 1.2");
        Expect(!Pictures.RetryTls(channel,1),"bounded retries");
        Expect(!Pictures.RetryTls(trust,0),"no retry for an untrusted certificate");
        Expect(!Pictures.RetryTls(System.Net.WebExceptionStatus.ProtocolError,0),"no retry on HTTP error");
        var msg=Pictures.DownloadError("python.zip",new Uri("https://example.org/private?redact"),trust);
        Expect(msg.Contains("example.org") && msg.Contains("python.zip") && !msg.Contains("private") && !msg.Contains("redact"),"local download diagnostics");
        Pictures.Verify(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"previews"));
        checks++;
        string a=Fresh("old","stock031");
        string b=Fresh("runner bin/bin","stock052");
        string c=Fresh("lmb1","lmb051"), d=Fresh("lmb2","lmb053");
        string e=Fresh("Vodka test","stock052");
        File.WriteAllText(Path.Combine(e,"vodka.exe"),"layout marker");
        string recent=Copy("current",Path.Combine(data,"runtime"));
        Application.EnableVisualStyles();
        Preview(c);
        Exercise(a,"VISE","0.3.1",true);
        Exercise(Path.GetDirectoryName(b),"VISE","0.5.2",true);
        Exercise(c,"LMB","0.3.1",true); Exercise(d,"LMB","0.3.1",true);
        Exercise(e,"Vodka","0.5.2",true); Exercise(recent,"VISE",Installation.Upgrade,false);
        var custom=Fresh("custom-input","lmb053");
        var customRoot=Path.Combine(custom,@"bin\vise");
        File.WriteAllText(Path.Combine(customRoot,@"plugins\vise-mnk.asi"),"custom input");
        File.WriteAllText(Path.Combine(customRoot,@"plugins\vise-mnk.ini"),"custom bindings");
        File.WriteAllText(Path.Combine(customRoot,@"plugins\vise-menu-settings.json"),"{}");
        var originalCustom=Snapshot(custom);
        var transaction=new Transaction(files,customRoot);
        string saved=transaction.Install(true);
        var after=Snapshot(custom);
        Expect(originalCustom.Where(s=>s.EndsWith("vise-mnk.asi") || s.EndsWith(".ini") ||
            s.EndsWith("vise-menu-settings.json") || s.EndsWith("vise_loader.dll") ||
            s.EndsWith("launcher.cmd")).All(s=>after.Contains(s)), "LMB input changed");
        transaction.Undo(saved);
        Expect(Snapshot(custom).SequenceEqual(originalCustom),"LMB custom input rollback");

        if(args.Length>1) Exercise(Copy("external",Path.GetFullPath(args[1])),"VISE","0.8.0",false);

        string error;
        Expect(Installation.Find(work,out error).Count==0 && error!=null && error.Contains("vise_core.dll"),
            "search beyond known directories says why (#87)");
        var two=Fresh("both","stock031");
        Fresh("both/bin","stock052");
        Expect(Installation.Find(two,out error).Count==2,"selecting between two installs");
        Expect(Installation.Nearby(Path.Combine(two,"unpacked")).Count==2,"nearby discovery");
        var adjacent=Fresh("games/vodka","stock052");
        File.WriteAllText(Path.Combine(adjacent,"vodka.exe"), "layout marker");
        Fresh("games/lmb","lmb053");
        var detected=Installation.Nearby(Path.Combine(work,"games","unpacked"));
        Expect(detected.Count==2 && detected.Any(t=>t.Kind=="Vodka") && detected.Any(t=>t.IsLmb),
            "adjacent Vodka and LMB");
        var test=Fresh("rollback","stock031");
        var tx=new Transaction(files,test);
        string plugin=Path.Combine(test,"plugins","modmee.asi"), file=Path.Combine(test,"plugins","modmee_core");
        File.WriteAllText(file,"blocking directory");
        var original=Snapshot(test);
        Reject(()=>tx.Install(false),"partial editor install");
        Expect(!File.Exists(plugin)&&Snapshot(test).SequenceEqual(original),"partial rollback");
        Expect(Directory.GetFiles(Path.Combine(test,"Modmee-backups"),"restored.txt",SearchOption.AllDirectories).Length==1,"did not reach rollback");
        File.Move(file,Path.Combine(test,"kept.txt"));
        using(File.Open(Path.Combine(test,"vise_core.dll"),FileMode.Open,FileAccess.Read,FileShare.None))
            Reject(()=>tx.Install(true),"locked VISE");
        string backup=tx.Install(false);
        File.Move(Path.Combine(backup,"installed.txt"),Path.Combine(backup,"pending.txt"));
        Expect(tx.Interrupted(),"interrupted state");
        Reject(()=>tx.Install(false),"ignored pending restore");
        tx.Undo(backup);
        Expect(!tx.Interrupted() && !File.Exists(plugin),"interrupted recovery");
        backup=tx.Install(false);
        File.WriteAllText(plugin,"later edit");
        Reject(()=>tx.Undo(backup),"overwrite later edit");
        Expect(File.ReadAllText(plugin)=="later edit","edit lost");
        string tmp=Copy("bad",data);
        File.AppendAllText(Path.Combine(tmp,"editor","plugins","modmee.asi"),"tamper");
        var untouched=Snapshot(b);
        Reject(()=>new Transaction(new Payload(tmp),b).Install(false),"changed payload");
        Expect(Snapshot(b).SequenceEqual(untouched),"changed target");
        var future=Fresh("future","stock052");
        string manifest=Path.Combine(future,"vise-bundle.json");
        File.WriteAllText(manifest,File.ReadAllText(manifest).Replace("0.5.2","1.0.0"));
        Reject(()=>new Transaction(files,future).Install(true),"newer VISE");
        File.WriteAllText(manifest,File.ReadAllText(manifest).Replace("1.0.0","0.3.1").Replace("1.0.2.1","2.0.0.1"));
        Reject(()=>new Transaction(files,future).Install(true),"other target build");
        var clean=Fresh("clean","stock031");
        string cleanBackup=new Transaction(files,clean).Install(true);
        Expect(File.Exists(Path.Combine(clean,"plugins","modmee.asi")) && cleanBackup!=null,"clean installation");
        Console.WriteLine("Clean standalone 0.3.1 upgraded for diagnostics: "+clean);
        var standard=Fresh("standard","stock052");
        Expect(new Transaction(files,standard).Install(true)!=null,"stock 0.5.2 upgrade");
        Console.WriteLine("PASS "+checks+" installer checks including partial writes, cancellation recovery, locks, later changes and tampering");
    }
}
