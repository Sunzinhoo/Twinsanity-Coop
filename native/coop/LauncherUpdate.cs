using System;
using System.IO;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;

sealed partial class Launcher
{
    bool automatic=true, checking, interacted, closed;
    string UpdatePath { get { return Path.Combine(folder,"User","auto-update.txt"); } }

    void InitUpdates()
    {
        try { automatic=!File.Exists(UpdatePath) || File.ReadAllText(UpdatePath).Trim()!="0"; }
        catch(IOException) { automatic=false; }
        catch(UnauthorizedAccessException) { automatic=false; }
        UpdateStatus("Port 1.4.1",automatic ? "Atualização automática ativa." : "Atualização manual.");
        Btn("VersionButton").Click+=delegate { ShowSettings(true); };
        Btn("CheckUpdate").Click+=delegate { CheckUpdate(true); };
        window.PreviewMouseDown+=delegate { interacted=true; };
        window.PreviewKeyDown+=delegate { interacted=true; };
        window.Closed+=delegate { closed=true; };
    }
    void OnUpdateStart(object sender,EventArgs args)
    {
        window.ContentRendered-=OnUpdateStart;
        CheckUpdate(false);
    }
    void UpdateStatus(string shortText,string details)
    {
        string version="Coop v"+Update.Current+"  •  ";
        Label("Version").Text=version+shortText;
        Label("UpdateStatus").Text=version+details;
    }
    bool Defer(bool manual)
    {
        return closed || pairing!=null || (manual ? Find<Border>("SettingsOverlay").Visibility!=Visibility.Visible
                                                  : !automatic || interacted);
    }
    async void CheckUpdate(bool manual)
    {
        if(checking || pairing!=null || closed) return;
        checking=true;
        Btn("CheckUpdate").IsEnabled=false;
        try
        {
            UpdateStatus("Verificando…","Consultando o GitHub…");
            var update=await Task.Run(()=>Update.Latest());
            if(update.Version<=Update.Current)
            {
                UpdateStatus("Atualizado","Versão mais recente.");
                return;
            }
            string newer="v"+update.Version+" disponível";
            UpdateStatus(newer,"Verifique agora para instalar a v"+update.Version+".");
            if(Defer(manual)) return;
            if(manual && MessageBox.Show(window,"Instalar a versão "+update.Version+" e reiniciar o launcher? Salve antes as alterações nas configurações.",
                "Atualização disponível",MessageBoxButton.YesNo,MessageBoxImage.Question)!=MessageBoxResult.Yes) return;
            UpdateStatus("Baixando v"+update.Version+"…","Baixando a atualização…");
            await Task.Run(()=>update.Download());
            if(Defer(manual))
            {
                UpdateStatus(newer,"Verifique novamente para instalar.");
                return;
            }
            try
            {
                update.Begin(folder);
                window.Close();
            }
            catch(Exception)
            {
                UpdateStatus(newer,"Feche o jogo e confira a permissão de escrita.");
            }
        }
        catch(System.Net.WebException) { UpdateStatus("Sem conexão","GitHub indisponível. Tente novamente."); }
        catch(Exception) { UpdateStatus("Falha ao verificar","Atualização inválida. Instalação cancelada."); }
        finally
        {
            checking=false;
            Btn("CheckUpdate").IsEnabled=true;
        }
    }
}
