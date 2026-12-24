// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

[assembly:System.Reflection.AssemblyTitle("Modmee installer")]
[assembly:System.Reflection.AssemblyDescription("Free software, source code: https://github.com/Modmee/modmee-character-editor")]
[assembly:System.Reflection.AssemblyCompany("Modmee open source project")]
[assembly:System.Reflection.AssemblyCopyright("Copyright (C) Modmee contributors. License: GPL-3.0-or-later")]
[assembly:System.Reflection.AssemblyProduct("Modmee Character Editor")]
[assembly:System.Reflection.AssemblyInformationalVersion("0.42.4")]
[assembly:System.Reflection.AssemblyVersion("0.42.4.0")]
[assembly:System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]

namespace Modmee.Setup
{
    public sealed class Window : Form
    {
        readonly Payload package;
        readonly ComboBox targets = new ComboBox();
        readonly TextBox path = new TextBox();
        readonly CheckBox upgrade = new CheckBox();
        readonly Label summary = new Label(), detail = new Label(), note = new Label();
        readonly Button shapes = new Button {Text="Import shapes"};
        readonly Button pictures = new Button {Text="Build pictures"};
        readonly Button install = new Button(), undo = new Button();
        readonly Color mint = Color.FromArgb(108,238,196), ink = Color.FromArgb(19,24,33),
            card = Color.FromArgb(36,46,61), muted = Color.FromArgb(185,199,218);
        Installation Selected { get { return targets.SelectedItem as Installation; } }
        string last;
        bool pending;

        public Window(Payload files, string folder)
        {
            package=files;
            Text="Modmee Character Editor  /  Install";
            Font=new Font("Segoe UI",10);
            BackColor=ink; ForeColor=Color.White;
            StartPosition=FormStartPosition.CenterScreen;
            ClientSize=new Size(688,528);
            FormBorderStyle=FormBorderStyle.FixedSingle; MaximizeBox=false;
            AutoScaleMode=AutoScaleMode.Dpi;
            AllowDrop=true;
            var heading = new Label { Text="Install Modmee", Font=new Font(Font.FontFamily,23,FontStyle.Bold) };
            Add(heading,30,18,400,54);
            var tag=new Label {Text="0.42.4", ForeColor=mint,TextAlign=ContentAlignment.MiddleRight};
            Add(tag,395,21,257,42);
            Add(new Label { Text="Choose a runner or VISE folder. You can also drop the folder here.",ForeColor=muted },34,83,620,30);
            targets.DropDownStyle=ComboBoxStyle.DropDownList;
            targets.DropDownWidth=850;
            targets.AccessibleName="Detected VISE installations";
            Add(targets,34,121,495,34);
            path.ReadOnly=true; path.BackColor=card; path.ForeColor=Color.White;
            path.AccessibleName="Destination folder";
            Add(path,34,121,495,34);
            var browse=new Button {Text="Browse..."};
            Style(browse,false); Add(browse,539,116,114,37);
            summary.Font=new Font(Font.FontFamily,12,FontStyle.Bold);
            Add(summary,34,174,622,32);
            detail.ForeColor=muted; Add(detail,34,210,622,45);
            upgrade.Text="Also update VISE to "+Installation.Upgrade;
            Add(upgrade,34,253,610,32);
            note.ForeColor=muted; Add(note,34,297,623,93);
            Style(install,true); Style(undo,false);
            Style(pictures,false); Add(pictures,258,401,151,47);
            Style(shapes,false); Add(shapes,34,462,180,40);
            Add(new Label {Text="VICBBE JSON presets   /   body, bones and skin", ForeColor=muted,
                TextAlign=ContentAlignment.MiddleLeft},230,462,424,40);
            shapes.Click+=delegate { ImportShapes(); };
            pictures.Click+=delegate { BuildPictures(); };
            Add(undo,34,401,221,47); Add(install,416,401,237,47);
            browse.Click+=delegate {
                using(var picker=new FolderBrowserDialog { Description="Select a runner folder or the folder containing vise_core.dll.",ShowNewFolderButton=false })
                    if(picker.ShowDialog(this)==DialogResult.OK) Locate(picker.SelectedPath);
            };
            DragEnter+=(s,e)=>{ if(e.Data.GetDataPresent(DataFormats.FileDrop)) e.Effect=DragDropEffects.Copy; };
            DragDrop+=(s,e)=>{var paths=(string[])e.Data.GetData(DataFormats.FileDrop); if(paths.Length==1) Locate(paths[0]);};
            targets.SelectedIndexChanged+=delegate { upgrade.Checked=false; Preview(); };
            upgrade.CheckedChanged+=delegate { Preview(); };
            install.Click+=delegate { Apply(false); };
            undo.Click+=delegate { Apply(true); };
            if(String.IsNullOrEmpty(folder))
            {
                foreach(var item in Installation.Nearby(AppDomain.CurrentDomain.BaseDirectory)) targets.Items.Add(item);
                Choose(null);
            }
            else Locate(folder);
        }

        void Add(Control c,int x,int y,int w,int h)
        {
            c.SetBounds(x,y,w,h); Controls.Add(c);
        }
        void Style(Button b,bool primary)
        {
            b.FlatStyle=FlatStyle.Flat; b.FlatAppearance.BorderSize=0;
            b.BackColor=primary?mint:card; b.ForeColor=primary?ink:Color.White;
            b.Font=new Font(Font.FontFamily,10,FontStyle.Bold);
        }

        void Locate(string folder)
        {
            targets.Items.Clear();
            string error=null;
            try { foreach(var item in Installation.Find(folder,out error)) targets.Items.Add(item); }
            catch(Exception e) { error=e.Message; }
            Choose(error);
        }

        void Choose(string error)
        {
            targets.SelectedIndex=targets.Items.Count==1?0:-1;
            path.Visible=targets.Items.Count<2;
            targets.Visible=targets.Items.Count>=2;
            path.Text=Selected==null?"  No installation selected":Selected.Root;
            path.SelectionStart=path.TextLength;
            path.ScrollToCaret();
            upgrade.Checked=false;
            Preview();
            if(targets.Items.Count==0 && error!=null) detail.Text=error;
        }

        void Preview()
        {
            var selected=Selected;
            shapes.Enabled=pictures.Enabled=install.Enabled=undo.Enabled=upgrade.Enabled=false;
            undo.Visible=upgrade.Visible=false;
            undo.Text="Undo last install"; install.Text="Install Modmee";
            note.Text="Close the game before installing. Keep a separate backup of your saves.";
            summary.Text=targets.Items.Count>1?"Select one of the detected installations":"Waiting for a VISE installation";
            detail.Text="Browse to your game runner or the folder containing vise_core.dll.";
            if(selected==null) return;
            try
            {
                var tx=new Transaction(package,selected.Root);
                last=tx.Last(); pending=tx.Interrupted();
                undo.Visible=undo.Enabled=last!=null;
                undo.Text=pending?"Recover interrupted install":"Undo last install";
                upgrade.Visible=upgrade.Enabled=selected.CanUpgrade && !pending;
                var config=pending?null:LmbConfig.Inspect(new Installation(selected.Root));
                var count=package.Select(selected,upgrade.Checked).Count;
                if(config!=null && config.Changed) count++;
                summary.Text=selected.Kind+"    /    VISE "+selected.VersionText;
                detail.Text=selected.Note;
                note.Text=(upgrade.Checked?"Updates the runtime, profiles and existing VISE plugins. ":"Keeps your installed VISE version. ")+
                    "Settings, input files and saves stay in place. Close the game first.\r\n"+
                    (selected.HasSlots?"Existing models are kept. See tools/README.md to update a slot loader.":
                    "Changed files are backed up in Modmee-backups.");
                if(config!=null && config.Notice!=null) note.Text=config.Notice;
                if(pending) note.Text="An earlier operation stopped. Close the game and use Recover to restore the previous files.";
                install.Enabled=!pending && count>0;
                pictures.Enabled=!pending && File.Exists(Files.At(selected.Root,"plugins/modmee.asi"));
                shapes.Enabled=pictures.Enabled && package.Select(selected,false).Count==0;
                install.Text=count==0?"Already up to date":upgrade.Checked?"Install with VISE update":"Install Modmee";
            }
            catch(Exception e){ detail.Text=e.Message; }
        }

        void ImportShapes()
        {
            var selected=Selected;
            if (selected==null || pending) return;
            using(var dialog=new OpenFileDialog {Title="Import local VICBBE presets", Multiselect=true,
                Filter="VICBBE presets (*.json)|*.json",RestoreDirectory=true}) {
                if (dialog.ShowDialog(this)!=DialogResult.OK) return;
                int ready=0,failed=0;
                string errors="";
                foreach (var file in dialog.FileNames) {
                    try { ShapeFiles.Import(selected.Root,file); ready++; }
                    catch (Exception ex) {
                        if (++failed<=3) errors+="\n"+Path.GetFileName(file)+" - "+ex.Message;
                    }
                }
                MessageBox.Show(this,ready+" files ready, "+failed+" skipped."+errors+
                    "\n\nUse F5 > Body > Load shape library or Refresh on the matching character."+
                    "\nModmee applies supported sliders within its limits. Includes compatible bone scales and skin settings.",
                    Text,MessageBoxButtons.OK,failed>0?MessageBoxIcon.Warning:MessageBoxIcon.Information);
            }
        }

        void BuildPictures()
        {
            var selected=Selected;
            if (selected==null || pending) return;
            try {
                string folder;
                using(var picker=new FolderBrowserDialog {Description="Choose game data containing packs.rpf and AppxManifest.xml",ShowNewFolderButton=false}) {
                    if(picker.ShowDialog(this)!=DialogResult.OK) return;
                    folder=picker.SelectedPath;
                }
                if(MessageBox.Show(this,"Build standalone pictures from your local game files? Close the game first. Allow 20 GB free on the system drive and tens of minutes.\n\n"+
                   "Downloads verified Python, Pillow, Node, Three.js and SixNG tools to this PC. No game data is uploaded. Existing packs are backed up.\n\n"+
                   Path.Combine(selected.Root,@"plugins\modmee_thumbs\stock.msc"),Text,MessageBoxButtons.OKCancel,
                   MessageBoxIcon.Information,MessageBoxDefaultButton.Button2)!=DialogResult.OK) return;
                using(var dialog=new Pictures(folder,selected.Root,AppDomain.CurrentDomain.BaseDirectory)) dialog.ShowDialog(this);
            } catch(Exception e) { MessageBox.Show(this,e.Message,Text); }
        }

        void Apply(bool restore)
        {
            var selected=Selected;
            if(selected==null) return;
            try
            {
                var tx=new Transaction(package,selected.Root);
                var config=restore?null:LmbConfig.Inspect(new Installation(selected.Root));
                string prompt=restore?"Restore the previous files? Later launcher settings edits will be kept.\n\n"+last:
                    "Apply these changes to "+selected.Root+"?\n\n"+
                    String.Join("\n",package.Select(selected,upgrade.Checked).Select(Payload.Relative))+
                    (config.Notice==null?"":"\n\n"+config.Notice);
                if(MessageBox.Show(this,prompt,Text,MessageBoxButtons.OKCancel,MessageBoxIcon.Question,
                    MessageBoxDefaultButton.Button2)!=DialogResult.OK) return;
                UseWaitCursor=true;
                string result;
                if(restore)
                {
                    tx.Undo(last);
                    result=tx.KeptConfig==null?"Previous files restored.":
                        "Restored the installation. Kept later changes in "+tx.KeptConfig+
                        ".\nCheck LARP_TTAS_SPINFIX and LARP_RECOMP_SYNC manually. Original settings, if present, are in "+last+@"\0.bak";
                }
                else
                {
                    string dir=tx.Install(upgrade.Checked,config);
                    result=dir==null?"Already up to date.":"Modmee installed. Use Build pictures here for local previews before launching, or open F5 in free roam.\n\nBackup\n"+dir;
                }
                MessageBox.Show(this,result,Text,MessageBoxButtons.OK,MessageBoxIcon.Information);
            }
            catch(Exception e) { MessageBox.Show(this,e.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning); }
            finally { UseWaitCursor=false; Locate(selected.Root); }
        }

        [STAThread]
        static int Main(string[] args)
        {
            try
            {
                var files=new Payload(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"payload"));
                files.Verify();
                if(args.Length==1 && args[0]=="--verify") return 0;
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.Run(new Window(files,args.Length==1?args[0]:null));
                return 0;
            }
            catch(Exception e)
            {
                if(args.Length==0 || args[0]!="--verify") MessageBox.Show(e.Message,"Modmee setup");
                return 1;
            }
        }
    }
}
