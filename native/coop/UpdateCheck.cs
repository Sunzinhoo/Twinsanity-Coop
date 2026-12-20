#if CHECK_UPDATES
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Diagnostics;

class UpdateCheck
{
    static void Require(bool test)
    {
        if(!test) throw new Exception("Update test failed");
    }
    static void Reject(Action attempt)
    {
        try { attempt(); }
        catch(InvalidDataException) { return; }
        throw new Exception("Invalid update accepted");
    }
    [STAThread]
    static int Main(string[] args)
    {
        if(args[0]=="--apply") return Update.Apply(int.Parse(args[1]));
        if(args[0]=="--online")
        {
            var release=Update.Latest();
            Require(release.Version==int.Parse(args[1]));
            Console.WriteLine("PASS: GitHub release v"+release.Version+" signed manifest");
            if(args.Length==3)
            {
                release.Download();
                release.Begin(AppDomain.CurrentDomain.BaseDirectory);
            }
            return 0;
        }
        var stage=Path.GetFullPath(args[0]);
        var manifest=File.ReadAllBytes(Path.Combine(stage,"coop.txt"));
        var update=Update.Parse(manifest);
        Require(update.Version==Update.Current);
        Require(Update.PackageName(24)=="Atualizacao-Coop-24.zip" && Update.PackageName(25)=="Update-25.zip");
        var zip=File.ReadAllBytes(Path.Combine(stage,Update.PackageName(Update.Current)));
        if(Update.Current>=25)
            Require(zip.SequenceEqual(File.ReadAllBytes(Path.Combine(stage,"Atualizacao-Coop-"+Update.Current+".zip"))));
        update.Verify(zip);
        Reject(()=>update.Download());
        manifest[Array.IndexOf(manifest,(byte)'|')+1]^=1;
        Reject(()=>Update.Parse(manifest));
        zip[24]^=1;
        Reject(()=>update.Verify(zip));
        zip[24]^=1;
        Console.WriteLine("PASS: signature, tampered manifest, tampered ZIP, same version");
        string root=Directory.CreateDirectory(Path.Combine(stage,"test-"+Guid.NewGuid().ToString("N"))).FullName;
        string dir=Directory.CreateDirectory(Path.Combine(root,"stage")).FullName;
        var files=new[]{"Jogar-Coop.exe","CrashTwinsanity.exe","LEIA-ME.txt"};
        foreach(string name in files) File.WriteAllText(Path.Combine(root,name),"original");
        foreach(string name in new[]{"User","Logs"}) File.WriteAllText(Path.Combine(Directory.CreateDirectory(Path.Combine(root,name)).FullName,"test"),"keep");
        update.Extract(dir);
        Reject(()=>Update.Replace(root,dir,delegate { throw new InvalidDataException(); }));
        foreach(string name in files) Require(File.ReadAllText(Path.Combine(root,name))=="original");
        update.Extract(dir);
        Update.Replace(root,dir,delegate {});
        foreach(string name in files)
            Require(File.ReadAllBytes(Path.Combine(root,name)).SequenceEqual(File.ReadAllBytes(Path.Combine(stage,"CoopOnline",name))));
        foreach(string name in new[]{"User","Logs"}) Require(File.ReadAllText(Path.Combine(root,name,"test"))=="keep");
        Console.WriteLine("PASS: rollback, install, User and Logs preserved");
        return 0;
    }
}
#endif
