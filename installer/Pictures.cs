// SPDX-License-Identifier: GPL-3.0-or-later
// Optional local renderer. No game files are sent to the dependency hosts.
using System;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Net;
using System.Linq;
using System.Threading;
using System.Windows.Forms;
using System.Threading.Tasks;

namespace Modmee.Setup
{
    public sealed class Pictures : Form
    {
        readonly string game, plugins, source;
        readonly TextBox log=new TextBox { Multiline=true, ReadOnly=true, Dock=DockStyle.Fill, ScrollBars=ScrollBars.Vertical };
        readonly Button pause=new Button { Text="Pause", Dock=DockStyle.Bottom, Height=38 };
        readonly CancellationTokenSource stop=new CancellationTokenSource();
        bool running=true;
        public Pictures(string folder, string target, string package)
        {
            game=folder;
            plugins=Path.Combine(target,"plugins");
            source=Path.Combine(package,"previews");
            Text="Modmee  /  Local item pictures";
            Width=645; Height=340;
            StartPosition=FormStartPosition.CenterParent;
            Controls.Add(log); Controls.Add(pause);
            pause.Click+=delegate { if (!running) Close(); else Cancel(); };
            FormClosing+=(s,e)=>{ if(running){ e.Cancel=true; Cancel(); } };
            Shown+=async delegate {
                try { await Task.Run((Action)Build); }
                catch(Exception e){ Say(stop.IsCancellationRequested?"Paused. Run Build pictures again to resume.":e.Message); }
                finally { running=false; pause.Text="Close"; pause.Enabled=true; }
            };
        }
        void Cancel() {
            stop.Cancel(); pause.Enabled=false;
            Say("Pausing. Completed batches stay on this PC.");
        }
        void Say(string line) {
            if(String.IsNullOrEmpty(line)) return;
            if(InvokeRequired){ BeginInvoke(new Action<string>(Say),line); return; }
            log.AppendText(line+Environment.NewLine);
        }
        static bool Busy() {
            foreach(var proc in Process.GetProcesses()) using(proc) {
                try {
                    if(System.Text.RegularExpressions.Regex.IsMatch(proc.ProcessName,
                        @"larp|vodka|americaslauncher|game[_-]?scarlett|gta[ _-]?(6|vi)|xenia|^vise(?:[_.-]|$)|^ahoy|^vicecity",
                        System.Text.RegularExpressions.RegexOptions.IgnoreCase)) return true;
                } catch(InvalidOperationException) { }
            }
            return false;
        }
        void Ready() {
            stop.Token.ThrowIfCancellationRequested();
            if(Busy()) throw new IOException("Close the game and its runner, then choose Build pictures again.");
        }
        // The framework compiler can leave a legacy protocol mask on WebClient.
        // Only this installer process changes, never the machine's TLS policy.
        public static string DownloadError(string name, Uri uri, WebExceptionStatus status) {
            string action = status == WebExceptionStatus.TrustFailure
                ? "Check Windows date, time and trusted certificates, including your proxy."
                : status == WebExceptionStatus.SecureChannelFailure
                ? "Windows could not negotiate TLS. Check Windows updates and HTTPS proxy settings."
                : "Check the connection and proxy settings.";
            return name+" from "+uri.Host+" ("+status+"). "+action+" Run Build pictures again to resume.";
        }
        public static bool RetryTls(WebExceptionStatus status, int attempt) {
            return status==WebExceptionStatus.SecureChannelFailure && attempt==0;
        }
        public static int FirstAttempt(SecurityProtocolType current) {
            // Legacy .NET apps can reject zero (SystemDefault) before the request
            // reaches WebClient. Only use it if the framework already selected it.
            return current==(SecurityProtocolType)0 ? 0 : 1;
        }
        static void Download(Uri uri, string name, string tmp, CancellationToken token, Action<string> note) {
            var saved=ServicePointManager.SecurityProtocol;
            try {
                for(int attempt=FirstAttempt(saved); ; attempt++) {
                    token.ThrowIfCancellationRequested();
                    if(attempt==1) ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
                    try {
                        using(var web=new WebClient()) {
                            web.Headers[HttpRequestHeader.UserAgent]="Modmee-LocalPictures/0.42.4";
                            var transfer=web.DownloadFileTaskAsync(uri,tmp);
                            using(token.Register(web.CancelAsync)) transfer.GetAwaiter().GetResult();
                        }
                        token.ThrowIfCancellationRequested();
                        return;
                    } catch(WebException e) {
                        token.ThrowIfCancellationRequested();
                        if(!RetryTls(e.Status,attempt)) throw new IOException(DownloadError(name,uri,e.Status),e);
                        note("Retrying "+uri.Host+" with TLS 1.2.");
                    }
                }
            } finally {
                if(ServicePointManager.SecurityProtocol!=saved) ServicePointManager.SecurityProtocol=saved;
            }
        }
        string Get(string home,string name,string url,string sha) {
            Ready();
            string dest=Files.At(home,name);
            if(Files.State(dest)==sha) return dest;
            if(File.Exists(dest)) throw new IOException("Unexpected file in tools cache. Check "+dest);
            Say("Getting "+name);
            string tmp=dest+"."+Guid.NewGuid().ToString("N");
            try {
                Download(new Uri(url),name,tmp,stop.Token,Say);
                stop.Token.ThrowIfCancellationRequested();
                if(Files.State(tmp)!=sha) throw new IOException("Download failed verification for "+name);
                File.Move(tmp,dest);
            } finally { if(File.Exists(tmp)) File.Delete(tmp); }
            return dest;
        }
        static string Q(string path) { return "\""+path.TrimEnd('\\')+"\""; }
        public static void Verify(string folder) {
            using(var reader=new StreamReader(typeof(Pictures).Assembly.GetManifestResourceStream("previews"))) {
                string line;
                while((line=reader.ReadLine())!=null) {
                    if(Files.State(Files.At(folder,line.Substring(66)))!=line.Substring(0,64))
                        throw new IOException("Missing or changed preview tool. Re-extract the ZIP.");
                }
            }
        }
        void Build() {
            Verify(source);
            Ready();
            if(!File.Exists(Path.Combine(game,"packs.rpf")) || !File.Exists(Path.Combine(game,"AppxManifest.xml")))
                throw new IOException("Select the game data folder containing AppxManifest.xml and packs.rpf.");
            var root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Modmee","PreviewTools-1");
            Files.NoLinks(root);
            Directory.CreateDirectory(root);
            if(new DriveInfo(Path.GetPathRoot(root)).AvailableFreeSpace < (20L<<30))
                Say("A fresh build needs 20 GiB. A completed cache can still be reused.");
            Say("Preparing local tools. The first run may take tens of minutes.");
            var python=Get(root,"python.zip","https://www.python.org/ftp/python/3.12.10/python-3.12.10-embed-amd64.zip",
                "4acbed6dd1c744b0376e3b1cf57ce906f9dc9e95e68824584c8099a63025a3c3");
            var pillow=Get(root,"pillow.zip","https://files.pythonhosted.org/packages/5d/7b/25a221d2c761c6a8ae21bfa3874988ff2583e19cf8a27bf2fee358df7942/pillow-12.2.0-cp312-cp312-win_amd64.whl",
                "7f84204dee22a783350679a0333981df803dac21a0190d706a50475e361c93f5");
            var node=Get(root,"node.exe","https://nodejs.org/dist/v22.22.2/win-x64/node.exe",
                "ae1a50511be58e987483fdbc12125407443926d2d394669ade2352776e920dd3");
            var three=Get(root,"three.module.js","https://cdn.jsdelivr.net/npm/three@0.169.0/build/three.module.js",
                "0a3368c165eea773490aec7b77c22de70e3eac288503409256fdbf4d12578416");
            var six=Get(root,"SixNG.zip","https://github.com/holdmysocks/SixNG/releases/download/v0.49.0/SixNG-v0.49.0-windows-x64.zip",
                "36a96062dab211be48014c49b712222072d278d3fbecabab1d8099e87ab1b74e");
            Ready();
            string runtime=Path.Combine(root,Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(runtime);
            try {
                ZipFile.ExtractToDirectory(python,runtime);
                ZipFile.ExtractToDirectory(pillow,runtime);
                string script=Path.Combine(source,@"tools\previews\previews.py");
                var start=new ProcessStartInfo(Path.Combine(runtime,"python.exe"),"-I -B -u "+Q(script)+
                    " --game "+Q(game)+" --source "+Q(source)+" --plugins "+Q(plugins)+
                    " --six-zip "+Q(six)+" --three "+Q(three)+" --node "+Q(node)+
                    " --body both --slots watch,neck,ears,bracelet,ring --story") {
                    WorkingDirectory=runtime, CreateNoWindow=true, UseShellExecute=false,
                    RedirectStandardOutput=true, RedirectStandardError=true
                };
                Ready();
                using(var proc=new Process { StartInfo=start }) {
                    proc.OutputDataReceived+=(s,e)=>Say(e.Data);
                    proc.ErrorDataReceived+=(s,e)=>Say(e.Data);
                    proc.Start();
                    proc.BeginOutputReadLine(); proc.BeginErrorReadLine();
                    while(!proc.WaitForExit(200)) if(stop.IsCancellationRequested && !proc.HasExited) {
                        // Only this supervisor. Closing its private job stops its renderer tree.
                        proc.Kill(); break;
                    }
                    proc.WaitForExit();
                    stop.Token.ThrowIfCancellationRequested();
                    if(proc.ExitCode!=0) throw new IOException("Picture build incomplete. Run again to resume.");
                }
            } finally {
                try { Directory.Delete(runtime,true); } catch(IOException) { }
            }
        }
    }
}
