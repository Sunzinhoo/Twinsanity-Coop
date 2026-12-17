using System;
using System.Diagnostics;
using System.IO.MemoryMappedFiles;
using System.Net;
using System.Text;
using System.Threading;

// Windows local mapping, privately named per game. Layout matches RoomData in coop.cpp.
// Only the launcher writes state/address/key, and only the game writes received.
sealed class HostRoom : IDisposable
{
    readonly MemoryMappedFile file;
    readonly MemoryMappedViewAccessor view;
    readonly string name;
    bool published;
    public Process Game {get;private set;}
    public int Received {get{return view.ReadInt32(40);}}
    public bool Published {get{return published;}}
    public HostRoom()
    {
        name=@"Local\Twinsanity-Coop-"+Guid.NewGuid().ToString("N");
        file=MemoryMappedFile.CreateNew(name,64);
        try {view=file.CreateViewAccessor();}
        catch {file.Dispose();throw;}
    }
    public void Launch(ProcessStartInfo start)
    {
        start.EnvironmentVariables["CTCOOP_HOST_CHANNEL"]=name;
        start.EnvironmentVariables.Remove("CTCOOP_GUEST");
        start.EnvironmentVariables.Remove("CTCOOP_ROOM");
        start.EnvironmentVariables.Remove("CTCOOP_PEER");
        Game=Process.Start(start);
        if(Game==null) throw new InvalidOperationException("Não foi possível iniciar o jogo.");
    }
    void State(int state)
    {
        Thread.MemoryBarrier();
        view.Write(0,state);
        Thread.MemoryBarrier();
    }
    public void Publish(string ip,string key,string partnerName)
    {
        if(published || key.Length!=32) throw new InvalidOperationException();
        view.WriteArray(4,IPAddress.Parse(ip).GetAddressBytes(),0,4);
        view.WriteArray(8,Encoding.ASCII.GetBytes(key),0,32);
        view.WriteArray(44,Nickname.Pack(partnerName),0,Nickname.Size);
        published=true;
        State(1);
    }
    public void CloseRoom()
    {
        if(!published) State(2);
    }
    public void Dispose()
    {
        CloseRoom();
        view.Dispose();
        file.Dispose();
        if(Game!=null) Game.Dispose(); // Keep the host game running even on cancel.
    }
}
