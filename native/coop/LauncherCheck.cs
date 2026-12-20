#if CHECK_LAUNCHER
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

sealed partial class Launcher
{
    static void Check(bool success, string message)
    {
        if(!success) throw new InvalidOperationException(message);
    }
    void Snapshot(string name)
    {
        var root=Find<Grid>("Root");
        var size=new Size(948,608);
        root.Measure(size);
        root.Arrange(new Rect(size));
        root.UpdateLayout();
        var bitmap=new RenderTargetBitmap(948,608,96,96,PixelFormats.Pbgra32);
        bitmap.Render(root);
        var image=new PngBitmapEncoder();
        image.Frames.Add(BitmapFrame.Create(bitmap));
        using(var stream=File.Create("build/"+name+".png")) image.Save(stream);
    }
    static void Until(Launcher creator, Launcher member, Func<bool> done)
    {
        var watch=Stopwatch.StartNew();
        while(!done())
        {
            if(watch.Elapsed.TotalSeconds>5) throw new TimeoutException("pairing");
            creator.pairing.Tick();
            member.pairing.Tick();
            System.Threading.Thread.Sleep(5);
        }
    }
    static ProcessStartInfo[] ConnectTest(string dir,bool radmin)
    {
        var creator=new Launcher(dir);
        var member=new Launcher(dir);
        member.Switch(true);
        Address local=new Address {IP="127.0.0.1", Name="Local"};
        if(radmin)
        {
            local=Addresses().FirstOrDefault(a=>a.Radmin);
            Check(local!=null,"Radmin VPN adapter unavailable");
        }
        creator.local=member.local=local;
        creator.nickname.Text="João_7";
        member.nickname.Text="Bia";
        creator.skipIntro=false;
        member.skipIntro=true;
        try
        {
            creator.Begin(null);
            member.Begin(local.IP);
            Until(creator,member,()=>creator.pairing.State==Pairing.Phase.Ready && member.pairing.State==Pairing.Phase.Ready);
            Check(creator.pairing.SessionKey.Length==32 && creator.pairing.SessionKey==member.pairing.SessionKey,"pairing secret");
            Check(creator.pairing.PartnerName=="Bia" && member.pairing.PartnerName=="João_7","nickname exchange");
            var settings=new[]{creator,member}.Select(ui=>ui.GameSettings(ui.pairing.Remote,ui.pairing.SessionKey,ui.local)).ToArray();
            Check(settings[0].EnvironmentVariables["CTCOOP_GUEST"]==null && settings[1].EnvironmentVariables["CTCOOP_GUEST"]=="1","roles");
            Check(settings[0].EnvironmentVariables["CTCOOP_SKIP_INTRO"]==null &&
                  settings[1].EnvironmentVariables["CTCOOP_SKIP_INTRO"]=="1","independent startup preferences");
            Check(settings.All(start=>start.EnvironmentVariables["CTCOOP_RADMIN_IP"]==(radmin?local.IP:null)),"adapter");
            Check(settings[0].EnvironmentVariables["CTCOOP_PARTNER"]=="Bia" &&
                  settings[1].EnvironmentVariables["CTCOOP_PARTNER"]=="João_7","only partner name delivered");
            Console.WriteLine("PASS: "+(radmin?"Radmin":"loopback")+" automatic entry and matching keys");
            return settings;
        }
        finally {creator.Stop();member.Stop();}
    }
    static void Headless(ProcessStartInfo start,string home,string iso,int seconds,bool guest)
    {
        Directory.CreateDirectory(home);
        var env=start.EnvironmentVariables;
        env["APPDATA"]=home; env["HOME"]=home;
        env["TWIN_SWEEP_LEVEL"]=@"Levels\Earth\Hub\Beach";
        env["TWIN_SWEEP_SECONDS"]=seconds.ToString(); env["TWIN_SCALE"]="1"; env["TWIN_SWEEP_IDLE"]="1";
        env["TWINSANITY_AUDIO"]="off";
        if(guest) env["TWIN_HOP"]="fly:5.6:0:-41.4:20,wait3,on:wumpa:0.3";
        env["TWIN_COOP_TAG_SHOT"]=Path.Combine(home,"tag.png");
        start.RedirectStandardOutput=start.RedirectStandardError=true;
        start.Arguments="--headless --quiet-stubs --snapshots \""+home+"\" --iso \""+Path.GetFullPath(iso)+"\"";
    }
    static void PlayTest(string iso, bool radmin, string mode)
    {
        string dir=Path.GetFullPath(@"build\native\cmake");
        Check(!File.Exists(Path.Combine(dir,"portable.txt")), "use an isolated non-portable build");
        string root=Path.GetFullPath("build/gui-test-"+Guid.NewGuid().ToString("N"));
        Console.WriteLine(root);
        var creator=new Launcher(dir);
        var member=new Launcher(dir);
        member.Switch(true);
        var addr=radmin?Addresses().FirstOrDefault(a=>a.Radmin):new Address{IP="127.0.0.1",Name="Local"};
        Check(addr!=null,"Radmin VPN adapter unavailable");
        creator.local=member.local=addr;
        creator.nickname.Text="João_7";
        member.nickname.Text="Bia";
        bool synchronized=mode=="sync";
        creator.Find<CheckBox>("SyncMode").IsChecked=synchronized;
        var start=creator.GameProcess();
        bool late=mode=="late", cancel=mode=="cancel";
        Headless(start,Path.Combine(root,"host"),iso,late?23:cancel?6:13,false);
        if(synchronized) start.EnvironmentVariables["TWIN_HOP"]="wait4,lethal";
        creator.StartHost(start);
        var game=creator.room.Game;
        int original=game.Id;
        var played=new System.Threading.ManualResetEventSlim();
        var log=new System.Text.StringBuilder();
        DataReceivedEventHandler record=(sender,args)=>{
            if(args.Data==null) return;
            lock(log) log.AppendLine(args.Data);
            if(args.Data.Contains("game: playing")) played.Set();
        };
        game.ErrorDataReceived+=record;
        game.OutputDataReceived+=record;
        game.BeginErrorReadLine();game.BeginOutputReadLine();
        try
        {
            Check(!game.HasExited && creator.pairing.State==Pairing.Phase.Listening,"host starts with server");
            if(late || cancel)
            {
                Check(played.Wait(50000),"host entered beach without peer");
                Console.WriteLine("Host playing solo before any connection");
            }
            if(cancel)
            {
                creator.room.CloseRoom();
                creator.pairing.Dispose();
                creator.pairing=null;
                Check(!game.HasExited && game.WaitForExit(30000) && game.ExitCode==0,"game still running after closing room");
                game.WaitForExit();
                Check(log.ToString().Contains("coop: room closed, continuing solo"),"host saw room closure");
                Console.WriteLine("PASS: closing room kept host process alive");
                return;
            }
            member.Begin(addr.IP);
            Until(creator,member,()=>creator.pairing.State==Pairing.Phase.Ready && member.pairing.State==Pairing.Phase.Ready);
            creator.Advance();
            Check(creator.room.Published && game.Id==original && !game.HasExited,"automatic join in original process");
            var guest=member.GameSettings(member.pairing.Remote,member.pairing.SessionKey,member.local);
            Headless(guest,Path.Combine(root,"guest"),iso,synchronized?13:8,true);
            using(var partner=Process.Start(guest))
            {
                var errors=partner.StandardError.ReadToEndAsync();
                var output=partner.StandardOutput.ReadToEndAsync();
                Check(partner.WaitForExit(90000) && partner.ExitCode==0,"guest exit");
                string guestLog=errors.Result+output.Result;
                File.WriteAllText(Path.Combine(root,"guest/game.log"),guestLog);
                Check(guestLog.Contains("coop: drew partner"),"guest rendered host");
                Check(guestLog.Split('\n').Any(s=>s.Contains("coop test: partner tag") && s.Contains("6 letters")),"guest sees host nickname");
            }
            Check(creator.room.Received==1,"host picked up session");
            Check(game.WaitForExit(90000) && game.ExitCode==0,"host exit");
            game.WaitForExit();
            string hostLog=log.ToString();
            File.WriteAllText(Path.Combine(root,"host/game.log"),hostLog);
            foreach(string line in hostLog.Split('\n').Where(s=>s.Contains("coop:") || s.Contains("game: playing"))) Console.WriteLine(line);
            if(synchronized)
            {
                Check(hostLog.Contains("coop: field down duration=5000") &&
                      hostLog.Contains("coop: spectating camera") && hostLog.Contains("coop: field revived"),
                      "host option reaches both games");
                Console.WriteLine("PASS: launcher sync, spectator and field revival");
            }
            Check(hostLog.Contains("coop: host started before pairing") && hostLog.Contains("coop: late join activated") &&
                hostLog.Contains("coop: drew partner") && hostLog.Contains("coop: received"),"host joined without restarting");
            Check(hostLog.Split('\n').Any(s=>s.Contains("coop test: partner tag") && s.Contains("3 letters")),"host sees guest nickname");
            Console.WriteLine("PASS: rendered only the partner nickname on each side");
            Console.WriteLine("PASS: "+mode+" automatic entry, original host process, both players rendered, Wumpa received");
        }
        finally {creator.Stop();member.Stop();}
    }
    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            var app=new Application();
            var ui=new Launcher(Path.GetFullPath("build/launcher-test-"+Guid.NewGuid().ToString("N")));
            ui.nickname.Text="";
            Check(ui.DisplayName=="Jogador 1" && Nickname.Valid("João_7") && Nickname.Valid("0123456789ABCDEF")
                  && !Nickname.Valid("0123456789ABCDEFG") && !Nickname.Valid("?!") && !Nickname.Valid("x\ny"),"nickname limits");
            string scratch=Path.GetFullPath("build/nickname-test-"+Guid.NewGuid().ToString("N"));
            var named=new Launcher(scratch);
            named.nickname.Text="  João_7  ";
            named.SaveNickname();
            Check(new Launcher(scratch).nickname.Text=="João_7","nickname persistence");
            Check(named.GameProcess().EnvironmentVariables["CTCOOP_SKIP_INTRO"]==null,"default startup");
            named.Btn("Settings").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Check(!named.Btn("Start").IsEnabled && !named.Btn("Start").IsDefault,"settings block start");
            named.Find<CheckBox>("SkipIntro").IsChecked=true;
            named.Btn("CancelSettings").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Check(named.Btn("Start").IsEnabled && named.Btn("Start").IsDefault && !named.skipIntro,"cancel setting");
            named.ShowSettings(true);
            named.Find<CheckBox>("SkipIntro").IsChecked=true;
            named.Find<CheckBox>("Automatic").IsChecked=false;
            named.Btn("SaveSettings").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            var reopened=new Launcher(scratch);
            Check(!reopened.automatic && ui.Btn("CheckUpdate").IsEnabled,"manual updates");
            Check(reopened.skipIntro && reopened.GameProcess().EnvironmentVariables["CTCOOP_SKIP_INTRO"]=="1","skip intro saved");
            reopened.ShowSettings(true);
            reopened.Find<CheckBox>("SkipIntro").IsChecked=false;
            reopened.Find<CheckBox>("Automatic").IsChecked=true;
            reopened.SaveSettings();
            Check(new Launcher(scratch).automatic,"automatic updates");
            Console.WriteLine("PASS: automatic and manual update settings");
            Check(!new Launcher(scratch).skipIntro && reopened.nickname.Text=="João_7","restore standard startup");
            Console.WriteLine("PASS: settings dialog, cancel, save, reopen and disable skip intro");
            Console.WriteLine("PASS: nickname limits and persistence");
            named.Switch(true);
            named.RememberHost("26.12.34.56");
            var recent=new Launcher(scratch);
            recent.Switch(true);
            Check(recent.peer.Text=="26.12.34.56" && recent.Label("PeerHint").Visibility==Visibility.Collapsed,
                  "Radmin address restored without requiring an active adapter");
            recent.peer.Text="10.0.0.8";
            recent.Switch(false);
            recent.RememberHost("10.0.0.9");
            recent.Switch(true);
            Check(recent.peer.Text=="10.0.0.8" && new Launcher(scratch).peer.Text=="26.12.34.56",
                  "editing, switching tabs and hosting cannot replace the saved host");
            recent.RememberHost("10.0.0.8");
            recent.RememberHost("127.0.0.1");
            recent.RememberHost("invalid");
            Check(new Launcher(scratch).peer.Text=="10.0.0.8","last successful LAN address");
            File.WriteAllText(recent.LastHostPath,"not an address");
            Check(new Launcher(scratch).peer.Text=="","ignore corrupt preference");
            File.Delete(recent.LastHostPath);
            Directory.CreateDirectory(recent.LastHostPath);
            recent.RememberHost("10.0.0.9");
            Console.WriteLine("PASS: last join IP, Radmin, LAN, host isolation and unavailable preference");
            var address=new Address{IP="10.0.0.5", Name="Wi-Fi"};
            var vpn=new Address{IP="26.12.34.56",Name="Radmin VPN",Radmin=true};
            ui.network.ItemsSource=new[]{address,vpn};
            ui.network.SelectedItem=vpn;
            ui.Label("Empty").Visibility=Visibility.Collapsed;
            ui.Btn("CopyIP").IsEnabled=true;
            ui.Hint();
            Check(ui.Prepare() && ui.local==vpn && ui.Find<StackPanel>("GuestPane").Visibility==Visibility.Collapsed,"host needs no guest IP");
            var sync=ui.Find<CheckBox>("SyncMode");
            Check(sync.Visibility==Visibility.Visible && ui.GameProcess().EnvironmentVariables["CTCOOP_SYNC"]==null,"host default");
            sync.IsChecked=true;
            sync.RaiseEvent(new RoutedEventArgs(CheckBox.ClickEvent));
            Check(ui.GameProcess().EnvironmentVariables["CTCOOP_SYNC"]=="1","host sync");
            Check(new Launcher(ui.folder).Find<CheckBox>("SyncMode").IsChecked==true,"sync preference saved");
            ui.Snapshot("launcher-host");
            ui.ShowSettings(true);
            ui.Find<CheckBox>("SkipIntro").IsChecked=true;
            ui.Snapshot("launcher-settings");
            ui.ShowSettings(false);
            ui.ShowOpenForTest();
            ui.guest.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Check(ui.Find<StackPanel>("HostPane").Visibility==Visibility.Collapsed,"guest hides network");
            Check(sync.Visibility==Visibility.Collapsed && ui.GameProcess().EnvironmentVariables["CTCOOP_SYNC"]==null,"guest follows host");
            Console.WriteLine("PASS: synchronized mode on host tab only");
            Check(ui.DisplayName=="Jogador 2","default guest nickname");
            ui.nickname.Text="João_7";
            ui.Snapshot("launcher-guest");
            Check(!ui.Prepare(),"blank IP");
            ui.peer.Text="10.0.0.5"; Check(!ui.Prepare(),"self IP");
            ui.peer.Text="10.0.0.8"; Check(ui.Prepare() && !ui.local.Radmin,"normal network");
            ui.peer.Text="26.1.2.3"; Check(ui.Prepare() && ui.local==vpn,"automatic Radmin selection");
            ui.network.ItemsSource=new[]{address};Check(!ui.Prepare(),"no Radmin adapter");
            Check(!GoodIP("8.8.8.8") && !GoodIP("10.0.0.256") && !GoodIP("127.1") && !GoodIP("100.128.0.1") &&
                  GoodIP("100.64.0.1") && GoodIP("192.168.1.1") && GoodIP("172.31.0.1"),"network ranges");
            Check(!GoodIP("26.0.0.0") && !GoodIP("26.255.255.255") && !GoodIP("26.300.1.1") &&
                  !GoodIP("26.1") && !GoodIP("27.0.0.1"),"Radmin range");
            Console.WriteLine("PASS: simplified forms, IP validation and Radmin detection");
            ConnectTest(ui.folder,false);
            if(args.Length>0) PlayTest(args[0],args.Contains("--radmin"),args.Contains("--sync")?"sync":args.Contains("--early")?"early":args.Contains("--cancel")?"cancel":"late");
            return 0;
        }
        catch(Exception ex){Console.Error.WriteLine(ex);return 1;}
    }
    void ShowOpenForTest()
    {
        ShowListening();
        Check(Label("Action").Text=="Fechar sala","open room state");
        Snapshot("launcher-open");
        Hint();
    }
}
#endif
