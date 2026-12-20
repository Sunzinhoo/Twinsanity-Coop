using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Reflection;
using System.Net.Sockets;
using System.Windows.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;

sealed class Address
{
    public string IP { get; set; }
    public string Name { get; set; }
    public bool Radmin { get; set; }
}

sealed partial class Launcher
{
    readonly Window window;
    readonly string folder;
    readonly ComboBox network;
    readonly TextBox peer, nickname;
    readonly Button host, guest;
    bool joining, skipIntro;
    Pairing pairing;
    HostRoom room;
    Address local;
    readonly DispatcherTimer timer=new DispatcherTimer { Interval=TimeSpan.FromMilliseconds(80) };
    static readonly Brush Mint = BrushOf("#83EBD7"), Muted = BrushOf("#B0B4CD"), Error = BrushOf("#FFBC88");
    static Brush BrushOf(string color) { return (Brush)new BrushConverter().ConvertFromString(color); }
    T Find<T>(string name) where T: FrameworkElement { return (T)window.FindName(name); }
    Button Btn(string name) { return Find<Button>(name); }
    TextBlock Label(string name) { return Find<TextBlock>(name); }

    // A 26/8 address is only usable when a matching Radmin interface is selected.
    static bool RadminIP(string ip)
    {
        return ip.StartsWith("26.",StringComparison.Ordinal) && ip!="26.0.0.0" && ip!="26.255.255.255";
    }
    // Mirror the game's peer ranges. Reject abbreviated and octal addresses.
    static bool GoodIP(string value)
    {
        IPAddress addr;
        if(!IPAddress.TryParse(value,out addr) || addr.ToString()!=value) return false;
        byte[] a=addr.GetAddressBytes();
        return a.Length==4 && (a[0]==10 || a[0]==127 || (a[0]==172 && a[1]>=16 && a[1]<32)
            || (a[0]==192 && a[1]==168) || (a[0]==100 && a[1]>=64 && a[1]<128) || RadminIP(value));
    }
    static List<Address> Addresses()
    {
        var list=new List<Address>();
        try
        {
            foreach(var adapter in NetworkInterface.GetAllNetworkInterfaces())
            {
                if(adapter.OperationalStatus!=OperationalStatus.Up || adapter.NetworkInterfaceType==NetworkInterfaceType.Loopback) continue;
                try
                {
                    foreach(var entry in adapter.GetIPProperties().UnicastAddresses)
                    {
                        string ip=entry.Address.ToString();
                        if(!GoodIP(ip) || ip.StartsWith("127.") || list.Any(a=>a.IP==ip)) continue;
                        bool vpn=RadminIP(ip);
                        if(vpn && adapter.Description.IndexOf("Radmin",StringComparison.OrdinalIgnoreCase)<0 &&
                           adapter.Name.IndexOf("Radmin",StringComparison.OrdinalIgnoreCase)<0) continue;
                        list.Add(new Address{IP=ip,Name=vpn?"Radmin VPN":adapter.Name,Radmin=vpn});
                    }
                }
                catch(NetworkInformationException) { }
            }
        }
        catch(NetworkInformationException) { }
        return list.OrderByDescending(a=>a.Radmin).ToList();
    }

    Launcher(string path)
    {
        folder=path;
        using(var xaml=Assembly.GetExecutingAssembly().GetManifestResourceStream("Launcher.xaml"))
            window=(Window)XamlReader.Load(xaml);
        var work=SystemParameters.WorkArea;
        double scale=Math.Min(1,Math.Min((work.Width-20)/window.Width,(work.Height-20)/window.Height));
        window.Width*=scale;
        window.Height*=scale;
        Find<Image>("Island").Source=Island.Make(folder);
        network=Find<ComboBox>("Network");
        peer=Find<TextBox>("Peer");
        nickname=Find<TextBox>("Nickname");
        nickname.MaxLength=Nickname.Size;
        nickname.TextChanged+=delegate {
            Label("NickHint").Visibility=nickname.Text.Length==0 ? Visibility.Visible : Visibility.Collapsed;
            Label("NickCount").Text=nickname.Text.Length+" / "+Nickname.Size;
            if(pairing==null && host!=null && guest!=null) Hint();
        };
        try
        {
            if(File.Exists(NickPath))
            {
                string saved=File.ReadAllText(NickPath).Trim();
                if(Nickname.Valid(saved)) nickname.Text=saved;
            }
        }
        catch(IOException) {}
        catch(UnauthorizedAccessException) {}
        host=Btn("Host");
        guest=Btn("Guest");
        foreach(var id in new[]{"TopDrag","ArtDrag"})
            Find<FrameworkElement>(id).MouseLeftButtonDown+=(s,e)=>{if(e.LeftButton==MouseButtonState.Pressed) window.DragMove();};
        Btn("Minimize").Click+=delegate{window.WindowState=WindowState.Minimized;};
        Btn("Exit").Click+=delegate{window.Close();};
        Btn("Help").Click+=delegate{Help();};
        Btn("Settings").Click+=delegate{ShowSettings(true);};
        InitUpdates();
        Btn("CancelSettings").Click+=delegate{ShowSettings(false);};
        Btn("SaveSettings").Click+=delegate{SaveSettings();};
        var sync=Find<CheckBox>("SyncMode");
        try { sync.IsChecked=File.Exists(SyncPath) && File.ReadAllText(SyncPath).Trim()=="1"; }
        catch(IOException) {}
        catch(UnauthorizedAccessException) {}
        sync.Click+=delegate {
            try {
                Directory.CreateDirectory(Path.GetDirectoryName(SyncPath));
                File.WriteAllText(SyncPath,sync.IsChecked==true ? "1" : "0");
            }
            catch(Exception ex) {
                if(!(ex is IOException) && !(ex is UnauthorizedAccessException)) throw;
                Note("A escolha vale para esta sala, mas não foi salva neste PC.",Error);
            }
        };
        try { skipIntro=File.Exists(IntroPath) && File.ReadAllText(IntroPath).Trim()=="1"; }
        catch(IOException) {}
        catch(UnauthorizedAccessException) {}
        Btn("Start").Click+=delegate{Action();};
        Btn("CopyIP").Click+=delegate{CopyIP();};
        Btn("Paste").Click+=delegate{PasteIP();};
        host.Click+=delegate{Switch(false);};
        guest.Click+=delegate{Switch(true);};
        peer.TextChanged+=delegate{
            Label("PeerHint").Visibility=peer.Text.Length==0 ? Visibility.Visible : Visibility.Collapsed;
            if(pairing==null) Hint();
        };
        try
        {
            if(File.Exists(LastHostPath))
            {
                string saved=File.ReadAllText(LastHostPath).Trim();
                if(HostIP(saved)) peer.Text=saved;
            }
        }
        catch(IOException) {}
        catch(UnauthorizedAccessException) {}
        timer.Tick+=delegate{Advance();};
        window.Closed+=delegate{Stop();};
        network.SelectionChanged+=delegate{if(pairing==null) Hint();};
        window.Activated+=delegate{if(pairing==null) Refresh();};
        window.PreviewKeyDown+=(s,e)=>{
            if(Find<Border>("SettingsOverlay").Visibility==Visibility.Visible)
            {
                if(e.Key==Key.Escape){ShowSettings(false); e.Handled=true;}
                return;
            }
            if(e.Key==Key.F5){if(pairing==null) Refresh(); e.Handled=true;}
            else if(e.Key==Key.Escape && !network.IsDropDownOpen)
            {
                if(pairing!=null && room==null){Stop();Hint();} else window.Close();
                e.Handled=true;
            }
        };
        Refresh();
        Switch(false);
    }

    string LastHostPath { get { return Path.Combine(folder,"User","last-host.txt"); } }
    static bool HostIP(string ip)
    {
        return GoodIP(ip) && !ip.StartsWith("127.",StringComparison.Ordinal);
    }
    void RememberHost(string ip)
    {
        // Only a successful join updates this local preference. A write
        // failure must not interrupt an already established connection.
        if(!joining || !HostIP(ip)) return;
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(LastHostPath));
            File.WriteAllText(LastHostPath,ip);
        }
        catch(IOException) {}
        catch(UnauthorizedAccessException) {}
    }

    string NickPath { get { return Path.Combine(folder,"User","nickname.txt"); } }
    string SyncPath { get { return Path.Combine(folder,"User","sync-mode.txt"); } }
    string IntroPath { get { return Path.Combine(folder,"User","skip-intro.txt"); } }

    void ShowSettings(bool open)
    {
        var toggle=Find<CheckBox>("SkipIntro");
        toggle.IsChecked=skipIntro;
        Find<CheckBox>("Automatic").IsChecked=automatic;
        Label("SettingsNote").Text="Esta escolha vale só para este PC.";
        Label("SettingsNote").Foreground=Muted;
        Find<Grid>("MainContent").IsEnabled=!open;
        Find<Border>("SettingsOverlay").Visibility=open ? Visibility.Visible : Visibility.Collapsed;
        Btn("Start").IsDefault=!open && pairing==null;
        Btn("SaveSettings").IsDefault=open;
        if(open) toggle.Focus(); else Btn("Settings").Focus();
    }

    void SaveSettings()
    {
        bool value=Find<CheckBox>("SkipIntro").IsChecked==true;
        bool auto=Find<CheckBox>("Automatic").IsChecked==true;
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(IntroPath));
            File.WriteAllText(IntroPath,value ? "1" : "0");
            if(auto!=automatic) File.WriteAllText(UpdatePath,auto ? "1" : "0");
        }
        catch(Exception ex)
        {
            if(!(ex is IOException) && !(ex is UnauthorizedAccessException)) throw;
            Label("SettingsNote").Foreground=Error;
            Label("SettingsNote").Text="Não foi possível salvar. Confira a permissão de escrita na pasta User.";
            return;
        }
        skipIntro=value;
        automatic=auto;
        ShowSettings(false);
    }
    string DisplayName
    {
        get
        {
            string text=nickname.Text.Trim();
            return text.Length==0 ? (joining ? "Jogador 2" : "Jogador 1") : text;
        }
    }
    void SaveNickname()
    {
        Directory.CreateDirectory(Path.Combine(folder,"User"));
        File.WriteAllText(NickPath,nickname.Text.Trim());
    }

    void Refresh()
    {
        var old=network.SelectedItem as Address;
        var list=Addresses();
        if(network.Items.Cast<Address>().Select(a=>a.IP+a.Name).SequenceEqual(list.Select(a=>a.IP+a.Name)) && network.ItemsSource!=null) return;
        network.ItemsSource=list;
        network.SelectedItem=list.FirstOrDefault(a=>old!=null && a.IP==old.IP) ?? list.FirstOrDefault();
        Label("Empty").Visibility=list.Count==0?Visibility.Visible:Visibility.Collapsed;
        Btn("CopyIP").IsEnabled=list.Count>0;
        Hint();
    }
    const string NeedRadmin="Ligue o Radmin VPN, entre na mesma rede do parceiro e pressione F5.";
    void Note(string message,Brush color)
    {
        Label("Notice").Text=message;
        Label("Notice").Foreground=color;
    }
    void State(string title,string info,string action,bool creating=false)
    {
        Find<CheckBox>("SyncMode").Visibility=creating ? Visibility.Visible : Visibility.Collapsed;
        Find<Border>("RoomStatus").Visibility=creating ? Visibility.Collapsed : Visibility.Visible;
        Label("StateTitle").Text=title;
        Label("StateInfo").Text=info;
        Label("Action").Text=action;
    }
    void Hint()
    {
        if(joining)
        {
            State("Conexão direta","Cole o IP de quem abriu a sala. O jogo inicia assim que a conexão for estabelecida.","Conectar");
            if(RadminIP(peer.Text.Trim()) && !network.Items.Cast<Address>().Any(a=>a.Radmin)) Note(NeedRadmin,Error);
            else Note("A rede será detectada automaticamente.",Muted);
        }
        else
        {
            State("Jogue com um amigo","O jogo abre na hora. Envie seu IP para o amigo entrar enquanto você joga.","Abrir sala",true);
            if(network.SelectedIndex<0) Note("Conecte-se à rede local ou VPN e pressione F5 para atualizar.",Error);
            else Note("Sem senha. Quem se conectar primeiro ocupa a segunda vaga.",Muted);
        }
    }
    void Switch(bool enter)
    {
        if(pairing!=null) return;
        joining=enter;
        Label("NickHint").Text=joining ? "Jogador 2" : "Jogador 1";
        Find<StackPanel>("HostPane").Visibility=joining?Visibility.Collapsed:Visibility.Visible;
        Find<StackPanel>("GuestPane").Visibility=joining?Visibility.Visible:Visibility.Collapsed;
        foreach(var b in new[]{host,guest})
        {
            bool active=b==(joining?guest:host);
            b.Background=active?BrushOf("#383F61"):Brushes.Transparent;
            b.Foreground=active?Brushes.White:Muted;
        }
        Hint();
        if(enter) { peer.Focus(); peer.SelectAll(); }
    }
    void CopyIP()
    {
        var address=network.SelectedItem as Address;
        if(address==null) return;
        try
        {
            Clipboard.SetText(address.IP);
            Note("IP copiado. Envie esse endereço ao seu amigo.",Mint);
        }
        catch(System.Runtime.InteropServices.ExternalException){Note("Não consegui copiar. Tente novamente.",Error);}
    }
    void PasteIP()
    {
        try
        {
            string text=Clipboard.GetText().Trim();
            if(!GoodIP(text)) { Note("Copie somente o IPv4 de quem abriu a sala.",Error); return; }
            peer.Text=text;
        }
        catch(System.Runtime.InteropServices.ExternalException){Note("Não consegui colar. Use Ctrl+V.",Error);}
    }

    bool Prepare()
    {
        if(!Nickname.Valid(DisplayName))
        {
            Note("Inclua uma letra ou número. Use letras, números, espaços, ponto, hífen ou _.",Error);
            nickname.Focus();
            return false;
        }
        if(!joining)
        {
            local=network.SelectedItem as Address;
            if(local==null) Hint();
            return local!=null;
        }
        string ip=peer.Text.Trim();
        if(!HostIP(ip)) { Note("Digite o IPv4 do anfitrião na rede local ou VPN.",Error); return false; }
        var addresses=network.Items.Cast<Address>();
        if(addresses.Any(a=>a.IP==ip)) { Note("Esse IP é seu. Informe o IP do anfitrião.",Error); return false; }
        if(RadminIP(ip))
        {
            local=addresses.FirstOrDefault(a=>a.Radmin);
            if(local==null) { Note(NeedRadmin,Error); return false; }
        }
        else
        {
            // Let Windows select the interface, as the game does for ordinary LANs.
            local=new Address{IP="0.0.0.0"};
        }
        return true;
    }
    void Begin(string target)
    {
        pairing=new Pairing(local.IP,target,DisplayName,ip=>GoodIP(ip) && RadminIP(ip)==local.Radmin);
        Btn("VersionButton").IsEnabled=false;
        Btn("Settings").IsEnabled=false;
        nickname.IsEnabled=host.IsEnabled=guest.IsEnabled=network.IsEnabled=peer.IsEnabled=Btn("Paste").IsEnabled=false;
        Btn("Start").IsDefault=false;
        ShowProgress();
        timer.Start();
    }
    void ShowListening()
    {
        State("Sala aberta","Você já pode jogar. Seu amigo entra automaticamente pelo seu IP.","Fechar sala");
        Note("Deixe o launcher minimizado. Fechar a sala mantém o jogo aberto.",Mint);
    }
    void ShowProgress()
    {
        switch(pairing.State)
        {
            case Pairing.Phase.Listening:
            case Pairing.Phase.Hello:
                ShowListening();
                break;
            case Pairing.Phase.Connecting:
                State("Conectando…","Procurando a sala do anfitrião na rede.","Cancelar");
                Note("Verifique se a sala já está aberta.",Muted);
                break;
            default:
                State("Preparando a partida…","Finalizando a conexão entre os dois computadores.","Cancelar");
                Note("",Muted);
                break;
        }
    }
    void Stop()
    {
        timer.Stop();
        Btn("Settings").IsEnabled=true;
        Btn("VersionButton").IsEnabled=true;
        if(pairing!=null) pairing.Dispose();
        pairing=null;
        if(room!=null) {room.Dispose();room=null;}
        nickname.IsEnabled=host.IsEnabled=guest.IsEnabled=network.IsEnabled=peer.IsEnabled=Btn("Paste").IsEnabled=true;
        Btn("Start").IsDefault=true;
    }
    void Failed(Exception ex)
    {
        bool launched=room!=null && room.Game!=null;
        Stop(); Hint();
        if(launched)
        {
            window.WindowState=WindowState.Normal;
            Btn("Start").IsEnabled=false;
            State("Sala encerrada","O jogo continua aberto no modo individual.","Sala encerrada");
        }
        if(ex is TimeoutException) Note("Tempo esgotado. Confira se a sala está aberta e tente de novo.",Error);
        else if(ex is SocketException && ((SocketException)ex).SocketErrorCode==SocketError.AddressAlreadyInUse)
            Note("Outra sala está usando esta porta. Feche a cópia extra do launcher.",Error);
        else Note("Falha na conexão. Confira a rede, o IP e se os dois usam a mesma versão.",Error);
    }
    void Action()
    {
        try
        {
            if(pairing!=null)
            {
                if(room!=null) window.Close();
                else { Stop(); Hint(); }
                return;
            }
            Refresh();
            if(!Prepare()) return;
            if(!File.Exists(Path.Combine(folder,"CrashTwinsanity.exe")) || !File.Exists(Path.Combine(folder,"portable.txt")))
            {
                Note("Extraia a pasta CoopOnline completa antes de abrir o launcher.",Error);
                return;
            }
            SaveNickname();
            if(joining) Begin(peer.Text.Trim());
            else
            {
                StartHost(GameProcess());
                window.WindowState=WindowState.Minimized;
            }
        }
        catch(UnauthorizedAccessException){Stop();Hint();Note("Sem permissão para gravar na pasta CoopOnline.",Error);}
        catch(Exception ex){Failed(ex);}
    }
    void StartHost(ProcessStartInfo start)
    {
        Begin(null);
        try
        {
            room=new HostRoom();
            if(local.Radmin) start.EnvironmentVariables["CTCOOP_RADMIN_IP"]=local.IP;
            room.Launch(start);
        }
        catch { Stop(); throw; }
    }
    void Advance()
    {
        if(pairing==null) return;
        try
        {
            if(room!=null)
            {
                if(room.Game.HasExited) { window.Close(); return; }
                if(room.Published)
                {
                    // Keep the mapping alive even if the partner connected before the first game frame.
                    if(room.Received!=0) window.Close();
                    return;
                }
            }
            var was=pairing.State;
            pairing.Tick();
            if(pairing.State==Pairing.Phase.Ready)
            {
                if(room!=null)
                {
                    room.Publish(pairing.Remote,pairing.SessionKey,pairing.PartnerName);
                    State("Parceiro conectado","A partida continua na janela do jogo.","Conectado");
                    Note("Finalizando a conexão…",Mint);
                    Btn("Start").IsEnabled=false;
                }
                else
                {
                    var start=GameSettings(pairing.Remote,pairing.SessionKey,local);
                    RememberHost(pairing.Remote);
                    Stop(); Hint(); Play(start);
                }
            }
            else if(was!=pairing.State) ShowProgress();
        }
        catch(Exception ex){Failed(ex);}
    }
    ProcessStartInfo GameProcess()
    {
        var start=new ProcessStartInfo(Path.Combine(folder,"CrashTwinsanity.exe")) {
            UseShellExecute=false, WorkingDirectory=folder, CreateNoWindow=true
        };
        foreach(var name in new[]{"CTCOOP_HOST_CHANNEL","CTCOOP_GUEST","CTCOOP_PEER","CTCOOP_ROOM","CTCOOP_RADMIN_IP","CTCOOP_PARTNER"})
            start.EnvironmentVariables.Remove(name);
        if(!joining && Find<CheckBox>("SyncMode").IsChecked==true) start.EnvironmentVariables["CTCOOP_SYNC"]="1";
        else start.EnvironmentVariables.Remove("CTCOOP_SYNC");
        if(skipIntro) start.EnvironmentVariables["CTCOOP_SKIP_INTRO"]="1";
        else start.EnvironmentVariables.Remove("CTCOOP_SKIP_INTRO");
        return start;
    }
    ProcessStartInfo GameSettings(string ip,string key,Address selected)
    {
        var start=GameProcess();
        start.EnvironmentVariables["CTCOOP_ROOM"]=key;
        start.EnvironmentVariables["CTCOOP_PEER"]=ip;
        start.EnvironmentVariables["CTCOOP_PARTNER"]=pairing.PartnerName;
        if(RadminIP(ip)) start.EnvironmentVariables["CTCOOP_RADMIN_IP"]=selected.IP;
        if(joining) start.EnvironmentVariables["CTCOOP_GUEST"]="1";
        return start;
    }
    void Play(ProcessStartInfo start)
    {
        try
        {
            using(var game=Process.Start(start))
            {
                if(game==null) { Note("Não foi possível abrir o jogo.",Error); return; }
            }
            window.Close();
        }
        catch(Exception ex){ Note("Não foi possível iniciar o jogo. " + ex.Message,Error); }
    }
    void Help()
    {
        try
        {
            using(var guide=Process.Start(Path.Combine(Environment.SystemDirectory,"notepad.exe"),
                "\""+Path.Combine(folder,"LEIA-ME.txt")+"\"")){}
        }
        catch(Exception){Note("Abra LEIA-ME.txt na pasta CoopOnline.",Error);}
    }

#if !CHECK_LAUNCHER
    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            int pid;
            if(args.Length==2 && args[0]=="--apply" && int.TryParse(args[1],out pid)) return Update.Apply(pid);
            var app=new Application();
            var launcher=new Launcher(AppDomain.CurrentDomain.BaseDirectory);
            if(args.Length==2 && args[0]=="--updated")
            {
                launcher.UpdateStatus("Atualizado","Atualização concluída.");
                System.Threading.Tasks.Task.Run(()=>Update.Cleanup(launcher.folder,args[1]));
            }
            else if(launcher.automatic) launcher.window.ContentRendered+=launcher.OnUpdateStart;
            return app.Run(launcher.window);
        }
        catch(Exception ex)
        {
            MessageBox.Show("Falha ao abrir o launcher. "+ex.GetBaseException().Message,"Coop Online",MessageBoxButton.OK,MessageBoxImage.Error);
            return 1;
        }
    }
#endif
}
