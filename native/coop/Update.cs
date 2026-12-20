using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows;

internal sealed class Update
{
    internal const int Current=26;
    const string Releases="https://github.com/Sunzinhoo/Twinsanity-Coop/releases/";
    const string LauncherFile="Jogar-Coop.exe", Helper="Update.exe", StagePrefix=".coop-update-";
    static readonly string[] Files={"LEIA-ME.txt","CrashTwinsanity.exe",LauncherFile};
    internal int Version;
    int size;
    string hash;
    byte[] manifest, archive;

    static byte[] Read(Stream source,int limit)
    {
        using(var output=new MemoryStream())
        {
            var buffer=new byte[65536];
            int count;
            while((count=source.Read(buffer,0,buffer.Length))>0)
            {
                if(output.Length+count>limit) throw new InvalidDataException();
                output.Write(buffer,0,count);
            }
            return output.ToArray();
        }
    }
    static byte[] Fetch(string path,int limit)
    {
        ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        var request=(HttpWebRequest)WebRequest.Create(Releases+path);
        request.UserAgent="Twinsanity-Coop/"+Current;
        request.Timeout=12000;
        request.ReadWriteTimeout=15000;
        request.MaximumAutomaticRedirections=6;
        request.CachePolicy=new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
        using(var response=(HttpWebResponse)request.GetResponse())
        using(var stream=response.GetResponseStream())
        {
            if(response.ResponseUri.Scheme!="https" || response.StatusCode!=HttpStatusCode.OK ||
                response.ContentLength>limit) throw new InvalidDataException();
            return Read(stream,limit);
        }
    }
    internal static Update Parse(byte[] data)
    {
        if(data.Length>2048) throw new InvalidDataException();
        string[] parts=Encoding.ASCII.GetString(data).TrimEnd('\r','\n').Split('|');
        if(parts.Length!=5 || parts[0]!="Twinsanity-Coop-1" || !Regex.IsMatch(parts[3],@"\A[0-9A-F]{64}\z"))
            throw new InvalidDataException();
        var message=Encoding.ASCII.GetBytes(string.Join("|",parts,0,4));
        using(var rsa=new RSACryptoServiceProvider(new CspParameters(24){Flags=CspProviderFlags.CreateEphemeralKey}))
        using(var input=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("UpdateKey.xml")))
        {
            rsa.PersistKeyInCsp=false;
            rsa.FromXmlString(input.ReadToEnd());
            if(!rsa.VerifyData(message,"SHA256",Convert.FromBase64String(parts[4]))) throw new InvalidDataException();
        }
        var update=new Update {
            Version=int.Parse(parts[1],NumberStyles.None,CultureInfo.InvariantCulture),
            size=int.Parse(parts[2],NumberStyles.None,CultureInfo.InvariantCulture), hash=parts[3],manifest=data
        };
        if(update.size<1 || update.size>64000000 || update.Version<1) throw new InvalidDataException();
        return update;
    }
    internal static Update Latest() { return Parse(Fetch("latest/download/coop.txt",2048)); }
    internal static string PackageName(int version)
    {
        return (version>=25 ? "Update-" : "Atualizacao-Coop-")+version.ToString(CultureInfo.InvariantCulture)+".zip";
    }
    internal void Download()
    {
        if(Version<=Current) throw new InvalidDataException();
        string tag=Version.ToString(CultureInfo.InvariantCulture);
        Verify(Fetch("download/v"+tag+"/"+PackageName(Version),size));
    }
    internal void Verify(byte[] bytes)
    {
        using(var sha=SHA256.Create())
            if(bytes.Length!=size || BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","")!=hash)
                throw new InvalidDataException();
        archive=bytes;
    }
    static void WriteNew(string path,byte[] bytes)
    {
        using(var output=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None))
            output.Write(bytes,0,bytes.Length);
    }
    static string Target(string root) { return Path.Combine(root,LauncherFile); }
    static void Ready(string root,bool includeLauncher)
    {
        if(!File.Exists(Path.Combine(root,"portable.txt"))) throw new IOException("Pasta incompleta.");
        foreach(var name in Files)
        {
            if(!includeLauncher && name==LauncherFile) continue;
            var path=Path.Combine(root,name);
            if((File.GetAttributes(path)&(FileAttributes.ReadOnly|FileAttributes.ReparsePoint))!=0)
                throw new IOException("Arquivo protegido.");
            using(File.Open(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None)) {}
        }
    }
    internal void Begin(string root)
    {
        if(Version<=Current || archive==null) throw new InvalidDataException();
        Ready(root,false);
        string id=Guid.NewGuid().ToString("N");
        var stage=Directory.CreateDirectory(Path.Combine(root,StagePrefix+id)).FullName;
        try
        {
            WriteNew(Path.Combine(stage,"coop.txt"),manifest);
            WriteNew(Path.Combine(stage,"coop.zip"),archive);
            string helper=Path.Combine(stage,Helper);
            File.Copy(Assembly.GetExecutingAssembly().Location,helper);
            using(var child=Process.Start(new ProcessStartInfo(helper,"--apply "+Process.GetCurrentProcess().Id) {
                WorkingDirectory=stage,UseShellExecute=false
            })) { if(child==null) throw new IOException(); }
        }
        catch { Cleanup(root,id); throw; }
    }
    internal void Extract(string stage)
    {
        using(var package=new ZipArchive(new MemoryStream(archive),ZipArchiveMode.Read))
        {
            if(package.Entries.Count!=Files.Length) throw new InvalidDataException();
            foreach(string name in Files)
            {
                var entry=package.GetEntry(name);
                int limit=name==LauncherFile ? 4000000 : name=="LEIA-ME.txt" ? 500000 : 128000000;
                if(entry==null || entry.Length<1 || entry.Length>limit) throw new InvalidDataException();
                using(var source=entry.Open()) WriteNew(Path.Combine(stage,name),Read(source,limit));
            }
        }
    }
    internal static void Replace(string root,string stage,Action after)
    {
        int done=0;
        try
        {
            foreach(string name in Files)
            {
                File.Replace(Path.Combine(stage,name),Path.Combine(root,name),Path.Combine(stage,name+".bak"));
                done++;
            }
            after();
        }
        catch
        {
            while(done>0)
            {
                string name=Files[--done];
                File.Replace(Path.Combine(stage,name+".bak"),Path.Combine(root,name),null);
            }
            throw;
        }
    }
    internal static int Apply(int pid)
    {
        var dir=new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory);
        if(!Regex.IsMatch(dir.Name,@"\A\.coop-update-[0-9a-f]{32}\z") || dir.Parent==null) return 1;
        string root=dir.Parent.FullName, stage=dir.FullName;
        string id=dir.Name.Substring(StagePrefix.Length);
        try
        {
            var update=Parse(File.ReadAllBytes(Path.Combine(stage,"coop.txt")));
            if(update.Version<=Current) throw new InvalidDataException();
            using(var zip=File.OpenRead(Path.Combine(stage,"coop.zip"))) update.Verify(Read(zip,update.size));
            update.Extract(stage);
            try
            {
                using(var parent=Process.GetProcessById(pid))
                    if(!parent.WaitForExit(20000)) throw new IOException();
            }
            catch(ArgumentException) {}
            Ready(root,true);
            if(!File.ReadAllBytes(Target(root)).SequenceEqual(File.ReadAllBytes(Assembly.GetExecutingAssembly().Location)))
                throw new InvalidDataException();
            Replace(root,stage,delegate {
                using(var process=Process.Start(new ProcessStartInfo(Target(root),"--updated "+id) {
                    WorkingDirectory=root,UseShellExecute=false
                })) { if(process==null) throw new IOException(); }
            });
            return 0;
        }
        catch(Exception ex)
        {
            MessageBox.Show("Não foi possível atualizar. Feche o jogo e abra o launcher novamente.\n"+ex.Message,
                "Coop Online",MessageBoxButton.OK,MessageBoxImage.Warning);
            return 1;
        }
    }
    internal static void Cleanup(string root,string id)
    {
        if(!Regex.IsMatch(id,@"\A[0-9a-f]{32}\z")) return;
        string stage=Path.Combine(root,StagePrefix+id);
        for(int tries=0;tries<12;tries++)
        {
            try
            {
                if(!Directory.Exists(stage) || (File.GetAttributes(stage)&FileAttributes.ReparsePoint)!=0) return;
                foreach(string name in new[]{Helper,"coop.txt","coop.zip"}.Concat(Files.Select(n=>n+".bak")))
                    File.Delete(Path.Combine(stage,name));
                Directory.Delete(stage,false);
                return;
            }
            catch(IOException) {}
            catch(UnauthorizedAccessException) {}
            Thread.Sleep(150);
        }
    }
}
