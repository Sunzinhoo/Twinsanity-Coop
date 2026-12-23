# Twinsanity Coop

Mod experimental para jogar Crash Twinsanity em dupla no Windows x64. Cada pessoa joga em seu PC, com câmera, controles e saves próprios. O launcher está em português.

[**Baixar o pacote completo**](https://github.com/Sunzinhoo/Twinsanity-Coop/releases/latest/download/CoopOnline.zip) · [Versões e atualizações](https://github.com/Sunzinhoo/Twinsanity-Coop/releases) · [Guia do jogador](native/coop/LEIA-ME.txt)

## Primeira partida

1. Extraia `CoopOnline.zip` em uma pasta com permissão de escrita. Cada jogador precisa de sua própria imagem do disco PAL europeu ou australiano (SLES-52568). O download não contém o jogo original.
2. Conectem os PCs à mesma rede local ou a uma VPN privada, como Radmin VPN. Usem uma rede de confiança. A primeira conexão aceita ocupa a segunda vaga, sem senha.
3. Abram `Jogar-Coop.exe` e escolham seus apelidos. Quem criar a sala pode jogar de imediato e copiar o IP para o parceiro. O outro jogador escolhe **Entrar na sala** e informa o IP recebido.
4. Durante a partida, **T** abre o chat e **F2** abre o menu da sala. Clique para escolher, use a roda do mouse para navegar e o botão direito para voltar.

## Conexão e resgate nas cavernas na v32

**Atualizem os dois PCs para a v32.** Fechem o jogo, abram **Jogar-Coop.exe** e aguardem a verificação. Para atualizar manualmente, usem a engrenagem e escolham **Verificar agora**.

- A conexão agora considera também a posição e os dados de sincronização do parceiro. Se a animação chegar incompleta, o personagem pode continuar se movendo enquanto o jogo recebe a posição.
- No modo sincronizado, o resgate de **5 segundos** pode começar mesmo logo após os dois entrarem no mesmo trecho. Quem cai assiste ao parceiro e quem sobrevive vê o contador no HUD.
- Na bola, o retorno é pelo checkpoint. A pé com Cortex, a dupla tenta voltar perto do parceiro em chão seguro. Os chefes continuam com **10 segundos**.

## Balões de espera e retorno ao checkpoint

No modo sincronizado, um balão compacto em pixel art com três pontinhos animados aparece sobre o jogador que chegou primeiro à cena. Os dois veem também um mini balão na linha desse jogador no HUD. A faixa com a contagem continua exclusiva para quem está esperando.

No modo sincronizado, se você morrer e voltar para dentro de uma cena que os dois já viram, o parceiro pode continuar no trecho seguinte. Você pode rever a cena ou apertar **Espaço** para pular quando o jogo permitir. Se os dois voltarem juntos, o pulo continua exigindo os dois votos. As cenas de treino da praia têm identificadores distintos nesta compilação. Usem a mesma versão nos dois PCs.

## Histórico de cenas na v29

No modo sincronizado, se o parceiro já concluiu uma cena da campanha nesta sessão e você ainda não, você pode assistir sozinho e pular com **1/1** quando o jogo permitir. Morrer ou voltar ao checkpoint mantém o histórico. Uma cena nova para os dois continua com votação **2/2**. A entrada dos chefes continua exigindo os dois jogadores.

## Resgate na campanha na v28

- No modo sincronizado, após 5 segundos, o jogo verifica o chão perto do parceiro e depois nos últimos pontos firmes de quem caiu. Se nenhum ponto servir ou o pouso falhar, o jogador volta ao checkpoint.
- Quando Crash e Cortex estão ligados a pé, o golpe fatal em qualquer um deles inicia o mesmo resgate. A dupla volta junta se houver espaço para os dois. Quem cai em um veículo volta ao checkpoint.
- A correção do resgate exige a v28 ou posterior nos dois PCs. Os chefes continuam com a contagem de 10 segundos.

## Correção da v27

- Corrigimos a espera que podia deixar os dois jogadores presos em “Falta 1 jogador” mesmo lado a lado, como na cena da praia.
- Se cada jogador ativar uma cena diferente e os dois ficarem bloqueados, cada um segue com a própria cena. Se o parceiro ainda estiver a caminho, a espera continua.
- Na mesma cena sincronizada, os dois continuam votando com **Espaço** para pular.

A partir da v27, o protocolo do modo sincronizado é incompatível com a v26.

## Novidades da v26

- Em **Criar sala**, o anfitrião pode ativar o **Modo sincronizado**. Nas cenas da campanha, quem chega primeiro vê quantos jogadores faltam. O parceiro continua jogando até chegar à mesma cena.
- Nesse modo, quem cai acompanha o parceiro por 5 segundos e volta perto dele se houver chão seguro. Nas lutas contra chefes, o resgate continua em 10 segundos.
- Quando aparecer **Espaço para pular**, pressione a tecla uma vez. Solo ou no modo normal, cada jogador pula a própria cena. Nas cenas sincronizadas, os dois precisam votar.
- Os ícones da votação são os mesmos do HUD de apelidos e acompanham a skin. O traço verde indica quem votou.

O modo sincronizado é experimental. Sigam o mesmo caminho e usem saves com progresso parecido.

## Novidades da v25

- Nina continua visível ao girar com Neo Cortex. Os dois aparecem durante o ataque, também na tela do parceiro.
- Em Cavern Catastrophe, o parceiro vê o brilho dos cristais coloridos e ouve as notas. A sequência correta aciona a plataforma nos dois jogos.
- A caixa verde com **!** vira metal e detona as Nitros do trecho carregado, com efeitos e sons. O giro da alavanca do detonador vermelho também aparece para o parceiro.
- O parceiro ouve o salto na lagarta, vê o percurso dela por baixo da terra após a pancada e vê a planta carnívora cair quando é derrotada.
- O apelido acima do parceiro fica amarelo, sem fundo e com a mesma fonte do HUD, incluindo o S corrigido. A lista lateral acompanha a área visível do jogo ao redimensionar a janela.

Usem a mesma versão e fiquem no mesmo trecho da fase. Cada PC mantém seu progresso e seus saves. As interações foram testadas com duas instâncias locais.

## Novidade da v24

Depois de uma conexão bem-sucedida, a aba **Entrar na sala** lembra o IP do anfitrião neste PC. Confira o endereço ou digite outro e clique em **Conectar**. Abrir uma sala ou cancelar uma tentativa mantém o endereço anterior.

## Aviso de queda da v23

Quando o apelido do parceiro fica vermelho e riscado, você ouve um aviso de queda. Quem caiu continua ouvindo os sons normais do jogo. O aviso toca uma vez por queda, inclusive durante o resgate de 10 segundos.

## Retratos e som de entrada da v22

Os retratos balançam mais e a entrada do parceiro tem um novo som. Quando alguém cai, o apelido treme e um risco vermelho atravessa o nome. Ao voltar, o nome dá um salto e recupera a cor original. O contador de vidas e o relógio de resgate ficam parados.

## Recursos da v21

- A lista na lateral mostra apelido, retrato da skin e vidas. Um som e uma animação sinalizam a entrada do parceiro. Na morte, o nome fica vermelho e riscado até o retorno.
- Quando os dois entram no círculo, começa a apresentação do chefe. Se alguém cair em combate, o parceiro precisa sobreviver por 10 segundos. O cronômetro aparece sobre o nome de quem caiu.
- A primeira luta contra Cortex e o Mecha-Bandicoot têm dano compartilhado e ataques sincronizados. Os demais chefes mantêm barras separadas. Os impactos continuam locais e podem variar com a latência.
- O Cortex que acompanha o outro Crash aparece também nos arremessos e na prancha.
- O anfitrião pode ativar o voo em primeira pessoa pelo F2 enquanto estiver a pé.

O código no ramo principal pode estar à frente da versão assinada. Para jogar em dupla, usem a mesma versão publicada em [Releases](https://github.com/Sunzinhoo/Twinsanity-Coop/releases/latest).

## Skins e teleporte

Cada jogador escolhe entre **Crash**, **Dr. Cortex**, **Nina** e **Original da fase**. O anfitrião usa **F2 → Escolher skin**. O convidado vai direto à lista. Os dois veem as escolhas. A aparência dura até fechar o jogo ou escolher outra. As habilidades e a colisão continuam sendo as do personagem da fase. Algumas animações especiais usam o modelo original.

Na v20, as skins acompanham o movimento do quadril e dos pés nas passadas, nos pulos e nas aterrissagens. A rotação do giro acompanha o ataque do jogo nas duas telas.

Somente o anfitrião pode ir até o parceiro ou trocar de fase pelo F2. Os atalhos do teclado continuam disponíveis.

A sincronização é experimental. O progresso da campanha é individual e algumas áreas internas exigem que os dois jogadores atravessem a passagem da fase. Salve antes de trocar de fase.

## Atualizações

Quem já usa as versões 03 a 17 deve instalar uma vez o arquivo [Update-29.zip](https://github.com/Sunzinhoo/Twinsanity-Coop/releases/download/v29/Update-29.zip) com o jogo e o launcher fechados. Extraia os três arquivos dentro de `CoopOnline` e mantenha a pasta `User`.

A partir da v18, o launcher consulta o GitHub Releases ao abrir. Aguarde o reinício automático se houver uma versão nova. Se começar a usar o launcher durante a consulta, a instalação fica para a próxima abertura. Use a engrenagem para mudar essa preferência ou **Verificar agora**. Sem internet, a versão instalada continua disponível.

O launcher verifica a assinatura do manifesto e o SHA-256 do pacote antes da instalação. O instalador atualiza somente `CrashTwinsanity.exe`, `Jogar-Coop.exe` e `LEIA-ME.txt`. O código de atualização não envia saves, logs ou dados da partida ao GitHub.

## Código e compilação

Este repositório contém os novos arquivos do mod e as alterações no port em [coop.patch](coop.patch). Para preparar uma cópia nova, abra o PowerShell na raiz deste repositório e execute:

```powershell
./prepare.ps1 -Destination ../Twinsanity-Build
```

Na pasta criada, siga as [instruções do port para Windows](https://github.com/GioPixelGH/Crash-Twinsanity-Windows/blob/e9f1a8aca7938058f42fd521500de45fa57011fd/native/WINDOWS.md) e o [guia de compilação e testes do mod](native/coop/README.md). Para manter o canal de atualizações, consulte [RELEASES.md](RELEASES.md).

## Créditos

Projeto de fãs baseado no [port de GioPixelGH](https://github.com/GioPixelGH/Crash-Twinsanity-Windows), com trabalho de Smartkin, HAB3X e demais colaboradores. Os direitos sobre o jogo pertencem aos respectivos titulares. Consulte a [licença do port](LICENSE-UPSTREAM) e os [avisos de terceiros](THIRD_PARTY_NOTICES.md).
