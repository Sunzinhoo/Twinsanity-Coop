# Publicar uma versão

O canal oficial é `Sunzinhoo/Twinsanity-Coop`. Quem mantém um fork deve alterar o endereço em `Update.cs` e criar a própria chave antes de distribuir o launcher. Somente a chave pública fica no repositório. A chave privada do canal oficial permanece no perfil Windows do mantenedor, no provedor CNG. Se perder o acesso à chave, será necessário distribuir um novo launcher manualmente. Para migrar de chave enquanto a anterior está disponível, assine uma versão de transição com a chave anterior e inclua a nova chave pública no launcher.

1. Atualize `Current` em `native/coop/Update.cs`, o guia e os arquivos do mod. O número deve ser inteiro e crescente. Atualize também `coop.patch` a partir das alterações nos arquivos rastreados do port original.
2. Compile o jogo e verifique as licenças das dependências. O script usa as licenças da distribuição do port em `../licenses`. Execute os comandos abaixo na raiz do port com o mod aplicado, no PC que assina as versões. Substitua 25 pelo número novo.

```powershell
./native/coop/make-release.ps1 -Output build/release25
./native/coop/check-update.ps1 -Output build/release25
```

3. Confira o conteúdo dos ZIPs e teste a versão em uma instalação isolada. A atualização pequena cobre os dois executáveis e o guia. Se mudar DLLs ou fontes, planeje primeiro uma versão de transição do atualizador. Mantenha o pacote completo com as licenças. Nunca inclua imagens de disco, logs preenchidos ou arquivos pessoais.
4. Publique o código revisado no repositório do mod. Crie um rascunho da release com a tag `v25` apontando para o commit correspondente e anexe somente os cinco arquivos de distribuição. A partir da v25, mantenha a cópia idêntica com o nome antigo para quem atualiza diretamente das versões 18 a 24. Depois de verificar os anexos, publique a release como a mais recente.

```powershell
gh release create v25 --repo Sunzinhoo/Twinsanity-Coop --target (git rev-parse HEAD) --draft --title "Coop Online v25" --notes-file notas.md build/release25/CoopOnline.zip build/release25/Update-25.zip build/release25/Atualizacao-Coop-25.zip build/release25/coop.txt build/release25/SHA256SUMS.txt
gh release edit v25 --repo Sunzinhoo/Twinsanity-Coop --draft=false --latest
```

O launcher consulta `releases/latest/download/coop.txt`. O manifesto contém o identificador do formato, a versão, o tamanho em bytes e o SHA-256 hexadecimal em maiúsculas separados por barras verticais. A assinatura RSA PKCS#1 v1.5 com SHA-256 cobre esses quatro campos em ASCII. O quinto campo contém a assinatura em Base64. O endereço do ZIP usa a tag da versão assinada. Uma versão igual ou menor não dispara a instalação.

## Assinar os pacotes já testados da v21

Se os dois ZIPs da v21 já estiverem no rascunho oficial, use o mesmo perfil Windows que assinou a v20. Confira os hashes com o responsável pela compilação e revise o código em uma cópia limpa deste commit. Com o GitHub CLI autenticado e o PowerShell aberto na raiz do mod, execute o comando abaixo. O script baixa os dois ZIPs, confere os hashes, assina com a chave CNG local, executa o teste de instalação, envia os dois arquivos de verificação e publica a versão. Sem o parâmetro de publicação, o processo termina após os testes locais.

```powershell
./native/coop/publish-draft.ps1 -UpdateHash 5A1378476C1AAF4AB84673FEDD83398BE1AD9393CF01A4CACB311CA864651C8D -FullHash 57CDAF735732D343B408B510BBBE49740FD6147A5023ECB0069F83255071A469 -Publish
```
