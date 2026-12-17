using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;

static class Nickname
{
    public const int Size=16;
    public static bool Valid(string name)
    {
        return name!=null && name.Length>=1 && name.Length<=Size && name==name.Trim()
            && name.Any(char.IsLetterOrDigit)
            && name.All(c=>c<=255 && (char.IsLetter(c) && (c<128 || c>=192)
                || c>='0' && c<='9' || " _.-".Contains(c)));
    }
    public static byte[] Pack(string name)
    {
        if(!Valid(name)) throw new InvalidDataException("Nickname inválido.");
        return Encoding.GetEncoding(28591).GetBytes(name.PadRight(Size,'\0'));
    }
    public static string Unpack(byte[] data)
    {
        string name=Encoding.GetEncoding(28591).GetString(data).TrimEnd('\0');
        if(!Valid(name)) throw new InvalidDataException("Nickname inválido.");
        return name;
    }
}

// Short-lived TCP connection between launchers. Only after both launchers
// confirm the same fresh key do the two games take over using UDP.
sealed class Pairing : IDisposable
{
    public enum Phase { Listening, Connecting, Hello, Reply, GuestProof, HostProof, Ready }
    public Phase State { get; private set; }
    public string Remote { get; private set; }
    public string SessionKey { get; private set; }
    public string PartnerName { get; private set; }
    const int Port=52568;
    const int BlobSize=72; // BCRYPT_ECCKEY_BLOB header + two 32-byte coordinates
    static readonly byte[] Magic=Encoding.ASCII.GetBytes("CTP3");
    readonly byte[] localName;
    readonly bool isHost;
    readonly Stopwatch clock=Stopwatch.StartNew();
    readonly Func<string,bool> allowed;
    readonly byte[] buffer=new byte[Magic.Length+BlobSize+Nickname.Size];
    int used;
    TcpListener listener;
    TcpClient client;
    IAsyncResult pending;
    ECDiffieHellmanCng identity;
    byte[] secret;

    public Pairing(string local, string target, string nickname, Func<string,bool> allow)
    {
        localName=Nickname.Pack(nickname);
        isHost=target==null;
        allowed=allow;
        try
        {
            var bind=IPAddress.Parse(local);
            if(target==null)
            {
                listener=new TcpListener(bind,Port);
                listener.ExclusiveAddressUse=true;
                listener.Start(2);
                Set(Phase.Listening);
            }
            else
            {
                Remote=target;
                client=new TcpClient(new IPEndPoint(bind,0));
                pending=client.BeginConnect(IPAddress.Parse(target),Port,null,null);
                Set(Phase.Connecting);
            }
        }
        catch { Dispose(); throw; }
    }
    void Set(Phase phase) { State=phase; used=0; clock.Restart(); }
    void Init()
    {
        client.NoDelay=true;
        client.SendTimeout=1000;
        identity=new ECDiffieHellmanCng(256);
        identity.KeyDerivationFunction=ECDiffieHellmanKeyDerivationFunction.Hash;
        identity.HashAlgorithm=CngAlgorithm.Sha256;
    }
    void Send(byte[] data) { client.GetStream().Write(data,0,data.Length); }
    void Hello() { Send(Magic.Concat(identity.PublicKey.ToByteArray()).Concat(localName).ToArray()); }
    bool Received(int size)
    {
        if(!client.Client.Poll(0,SelectMode.SelectRead)) return false;
        if(client.Available==0) throw new EndOfStreamException();
        int n=client.GetStream().Read(buffer,used,Math.Min(size-used,client.Available));
        if(n==0) throw new EndOfStreamException();
        used+=n;
        return used==size;
    }
    void Derive()
    {
        if(!buffer.Take(Magic.Length).SequenceEqual(Magic)) throw new InvalidDataException();
        PartnerName=Nickname.Unpack(buffer.Skip(Magic.Length+BlobSize).ToArray());
        using(var key=CngKey.Import(buffer.Skip(Magic.Length).Take(BlobSize).ToArray(),CngKeyBlobFormat.EccPublicBlob))
            secret=identity.DeriveKeyMaterial(key);
    }
    byte[] Proof(string role)
    {
        // Both endpoints confirm the names in the same order, host first.
        var partner=Nickname.Pack(PartnerName);
        var names=isHost ? localName.Concat(partner) : partner.Concat(localName);
        using(var mac=new HMACSHA256(secret))
            return mac.ComputeHash(Encoding.ASCII.GetBytes("CTP3/"+role).Concat(names).ToArray());
    }
    void Ready()
    {
        // The second slot is now taken. Stop accepting before waiting for game startup.
        if(listener!=null) {listener.Stop();listener=null;}
        SessionKey=BitConverter.ToString(Proof("game"),0,16).Replace("-","").ToLowerInvariant();
        Set(Phase.Ready);
    }
    void ResetPeer()
    {
        if(client!=null) client.Close();
        if(identity!=null) identity.Dispose();
        if(secret!=null) Array.Clear(secret,0,secret.Length);
        client=null; identity=null; secret=null; Remote=null; PartnerName=null;
        Set(Phase.Listening);
    }
    public void Tick()
    {
        if(State==Phase.Ready) return;
        if(State==Phase.Listening)
        {
            if(!listener.Pending()) return;
            client=listener.AcceptTcpClient();
            Remote=((IPEndPoint)client.Client.RemoteEndPoint).Address.ToString();
            if(!allowed(Remote)) {ResetPeer();return;}
            Init();
            Set(Phase.Hello);
            return;
        }
        try
        {
            int limit=State==Phase.Hello?4:12;
            if(clock.Elapsed.TotalSeconds>limit) throw new TimeoutException();
            switch(State)
            {
                case Phase.Connecting:
                    if(!pending.IsCompleted) break;
                    client.EndConnect(pending);
                    Init(); Hello(); Set(Phase.Reply);
                    break;
                case Phase.Hello:
                    if(Received(buffer.Length)) { Derive(); Hello(); Set(Phase.GuestProof); }
                    break;
                case Phase.Reply:
                    if(Received(buffer.Length))
                    {
                        Derive(); Send(Proof("guest")); Set(Phase.HostProof);
                    }
                    break;
                case Phase.GuestProof:
                case Phase.HostProof:
                    if(!Received(32)) break;
                    bool host=State==Phase.GuestProof;
                    if(!buffer.Take(32).SequenceEqual(Proof(host?"guest":"host"))) throw new InvalidDataException();
                    if(host) Send(Proof("host"));
                    Ready();
                    break;
            }
        }
        catch(Exception ex)
        {
            if(listener==null || !(ex is IOException || ex is SocketException || ex is TimeoutException ||
                ex is CryptographicException || ex is InvalidDataException || ex is ArgumentException)) throw;
            ResetPeer();
        }
    }
    public void Dispose()
    {
        ResetPeer();
        if(listener!=null) listener.Stop();
        listener=null;
    }
}
