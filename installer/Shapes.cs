// SPDX-License-Identifier: GPL-3.0-or-later
// Local interchange with the VICBBE schema 1 morph map. No game files required.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Modmee.Setup
{
    public static class ShapeFiles
    {
        const string Names="gcbreastheight gcbreasts gcbreastspacing gcbutt gcchestheight gccleavage gchipheight gchipwidth gcmuscleback gcmusclebelly gcmusclebiceps gcmusclebutt gcmusclecalf gcmusclechest gcmuscleforearm gcmusclehip gcmusclemuffin gcmuscleneck gcmuscleshoulder gcmusclethigh gcmuscletriceps gcmuscleupperarm gcplasticbreasts gcweightback gcweightbelly gcweightbutt gcweightcalf gcweightchest gcweightforearm gcweighthip gcweightmuffin gcweightneck gcweightshoulder gcweightthigh gcweightupperarm";
        const string FemaleOnly="gcbreasts gcbreastheight gcbreastspacing gccleavage gcplasticbreasts";
        static readonly UTF8Encoding Utf8=new UTF8Encoding(false,true);

        static int Extras(Dictionary<string,object> obj, string gender, StringBuilder output)
        {
            // Field order corresponds to core/body_finish.hpp. No paths or texture data.
            int count=0;
            Action<int,int> add=(i,value)=>{
                output.AppendFormat(CultureInfo.InvariantCulture,"@{0} {1}\n",i,value);
                count++;
            };
            object raw;
            if (obj.TryGetValue("normal_tier",out raw)) {
                int tier=Array.IndexOf(new[]{"auto","smooth","athletic","six_pack_abs","heavy","ripped","bodybuilder"},raw as string)+1;
                if (tier>0) add(10,gender=="male" && tier>5 ? 4 : tier);
            }
            foreach (string section in new[]{"bones","details"}) {
                if (!obj.TryGetValue(section,out raw) || raw==null) continue;
                var fields=raw as Dictionary<string,object>;
                if (fields==null) throw new IOException("Invalid "+section+" settings.");
                bool bone=section=="bones";
                string[] keys=bone ? new[]{"waist_bone_scale","butt_bone_scale","thigh_bone_scale","calf_bone_scale","breast_bone_scale"}
                                   : new[]{"stretchmarks","cellulite","tanlines"};
                for(int j=0;j<keys.Length;j++){
                    string key=keys[j];
                    if ((bone && j==4 && gender=="male") || !fields.TryGetValue(key,out raw)) continue;
                    if (!(raw is int || raw is long || raw is decimal || raw is double))
                        throw new IOException("Invalid number for "+key+".");
                    double v=Convert.ToDouble(raw,CultureInfo.InvariantCulture);
                    if (Double.IsInfinity(v) || Double.IsNaN(v)) throw new IOException("Invalid "+key+".");
                    object style;
                    if (!bone && fields.TryGetValue(key+"_style",out style) && "off"==style as string) v=0;
                    int pct=(int)Math.Round(100*Math.Max(bone ? 0.75 : 0,Math.Min(bone?1.35:1,v)),MidpointRounding.AwayFromZero);
                    int first=bone ? Math.Max(0,2*j-1) : 11+j;
                    add(first,pct);
                    if (bone && j!=0) add(first+1,pct);
                }
            }
            return count;
        }

        static string ConvertShape(string source,out string gender)
        {
            if (!String.Equals(Path.GetExtension(source),".json",StringComparison.OrdinalIgnoreCase))
                throw new IOException("Choose a JSON preset.");
            string input;
            using (var stream=File.OpenRead(source)) {
                if (stream.Length<2 || stream.Length>65536) throw new IOException("Preset must fit in 64 KiB.");
                using(var reader=new StreamReader(stream,Utf8)) input=reader.ReadToEnd();
            }
            var parser=new JavaScriptSerializer {MaxJsonLength=65536,RecursionLimit=12};
            var obj=parser.DeserializeObject(input) as Dictionary<string,object>;
            object version,sex,label,map;
            if (obj==null || !obj.TryGetValue("schema_version",out version) || !Object.Equals(version,1) ||
                !obj.TryGetValue("gender",out sex) || !obj.TryGetValue("name",out label) ||
                !obj.TryGetValue("morphs",out map))
                throw new IOException("Expected a VICBBE version 1 preset with a name, gender and morphs.");
            gender=sex as string;
            if (gender!="male" && gender!="female") throw new IOException("Unknown preset gender.");
            string name=(label as string ?? "").Trim();
            if (name.Length==0 || name.Any(Char.IsControl) || Utf8.GetByteCount(name)>160)
                throw new IOException("Choose a short, single-line preset name.");
            var data=map as Dictionary<string,object>;
            if (data==null) throw new IOException("Expected a map of body sliders.");
            var output=new StringBuilder("Modmee shape 1 "+gender+"\n"+name+"\n");
            int count=0;
            foreach (string key in Names.Split(' ')) {
                object v;
                if (!data.TryGetValue(key,out v) || (gender=="male" && FemaleOnly.Split(' ').Contains(key))) continue;
                if (!(v is int || v is long || v is decimal || v is double))
                    throw new IOException("Invalid number for "+key+".");
                var value=Convert.ToDouble(v,CultureInfo.InvariantCulture);
                if (Double.IsInfinity(value) || Double.IsNaN(value)) throw new IOException("Invalid value for "+key+".");
                value=Math.Max(-1.5,Math.Min(1.5,value));
                output.Append(key+" "+value.ToString("0.######",CultureInfo.InvariantCulture)+"\n");
                count++;
            }
            count+=Extras(obj,gender,output);
            if (count==0) throw new IOException("This preset has no supported body sliders.");
            return output.Append("end\n").ToString();
        }

        public static string Import(string root,string source)
        {
            string gender,content;
            try { content=ConvertShape(source,out gender); }
            catch(ArgumentException e) { throw new IOException("Invalid JSON or text encoding.",e); }
            catch(InvalidOperationException e) { throw new IOException("Invalid JSON preset.",e); }
            string dir=Files.At(root,"plugins/modmee_shapes/"+gender);
            Directory.CreateDirectory(dir);
            var temp=Files.At(dir,Guid.NewGuid().ToString("N")+".tmp");
            bool created=false;
            try {
                using (var file=new FileStream(temp,FileMode.CreateNew,FileAccess.Write)) {
                    created=true;
                    var bytes=Utf8.GetBytes(content);
                    file.Write(bytes,0,bytes.Length);
                }
                string hash=Files.Hash(temp);
                string target=Files.At(dir,hash+".shape");
                if (File.Exists(target)) {
                    if (Files.Hash(target)!=hash) throw new IOException("An edited shape occupies the target. It was kept.");
                    return target;
                }
                if (Directory.EnumerateFiles(dir,"*.shape").Take(256).Count()>=256)
                    throw new IOException("This character already has 256 shapes.");
                File.Move(temp,target);
                return target;
            } finally { if (created && File.Exists(temp)) File.Delete(temp); }
        }
    }
}
