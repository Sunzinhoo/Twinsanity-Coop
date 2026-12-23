# Coop online experimental para Windows

O guia para jogar está em [LEIA-ME.txt](LEIA-ME.txt). A base do projeto é o commit `e9f1a8a` de Crash Twinsanity for Windows 1.4.1. As alterações ficam no código do port e exigem recompilação.

## Compilação

Use a configuração do [port para Windows](../WINDOWS.md) e o disco PAL. Configure as dependências em `build` e o PS2DEV em `local.json`. Execute os comandos na raiz do port preparado pelo PowerShell.

```powershell
$llvm = (Get-Item build\llvm-mingw-*\bin).FullName
$env:Path = "$llvm;$((Resolve-Path .venv\Scripts).Path);$env:Path"
$env:PYTHONUTF8 = '1'
cmake --build build/native/cmake -- -j5
./native/coop/build-launcher.ps1 -Check
```

Para montar uma pasta limpa e um ZIP no caminho indicado, rode `./native/coop/package.ps1 -Output build/package/CoopOnline`. Escolha um destino novo. O pacote usa as DLLs do build. Mantenha as licenças junto dele.

O launcher usa WPF e o compilador do .NET Framework do Windows. O XAML e a arte vetorial ficam dentro do executável. A fonte Luckiest Guy é carregada da pasta fonts.

Ao abrir a sala, o launcher escuta em TCP 52568 na rede escolhida e inicia o jogo do anfitrião imediatamente. A primeira conexão que concluir a troca de chaves ocupa a segunda vaga. Não há senha nem autorização manual. Usem uma rede de confiança. Pairing.cs negocia uma chave efêmera com ECDH P-256. O parceiro recebe a chave pelo ambiente do processo filho. Para o anfitrião, HostRoom.cs e coop.cpp usam um mapeamento local do Windows, exclusivo dessa execução, que permite entregar o IPv4 e a chave ao jogo que já está rodando. O launcher mantém o mapeamento até o jogo ler os dados, mesmo quando o parceiro entra antes do primeiro quadro.

## Último IP da sala

O launcher guarda o IPv4 em User/last-host.txt quando o convidado conclui a conexão. Ao reabrir, preenche o campo da aba Entrar na sala, mantendo a validação da rede e do Radmin ao conectar. O anfitrião não grava o IP do convidado. Uma tentativa cancelada ou com erro preserva o último IP válido. Para esquecer o endereço, feche o launcher e remova User/last-host.txt.

## Inicialização

Na engrenagem, a opção "Pular introdução" salva 1 ou 0 em `User/skip-intro.txt`. O padrão é desligado. O launcher passa `CTCOOP_SKIP_INTRO=1` apenas ao seu próprio processo do jogo. Em `quickstart.cpp`, a opção mantém a inicialização de recursos, troca o destino dos logotipos pelo carregamento do título e abre o menu principal uma única vez. O modo de teste `--quick` continua iniciando uma partida por conta própria.

## Nicknames

O launcher salva o campo em `User/nickname.txt`. A conexão CTP3 usa nomes de até 16 bytes em Latin-1 e inclui os dois nomes nas confirmações da sessão. Os launchers anteriores não são compatíveis. O apelido remoto chega ao jogo pelo campo no deslocamento 44 do mapeamento do anfitrião ou pela variável `CTCOOP_PARTNER` do convidado. O formato das poses UDP continua igual.

O jogo calcula a posição acima das articulações do parceiro, usa a mesma câmera e transformação que desenham o personagem e entrega uma etiqueta por quadro à interface. A etiqueta respeita as barras laterais e só aparece se a projeção estiver na tela e a menos de 60 unidades da câmera. Como parte da interface, ela pode aparecer sobre obstáculos. O teste do launcher usa nomes diferentes e salva a imagem de cada lado em `host/tag.png` e `guest/tag.png` na pasta do teste.

### Lista da sessão

O jogo lê o apelido local em UTF-8 de User/nickname.txt ao abrir no modo cooperativo. Na lateral esquerda, SessionOverlay.h desenha o anfitrião em cima e o convidado embaixo. A opção original usa progress.play.character. As skins escolhidas pelo F2 têm prioridade. O painel usa a contagem de reservas de oleg.cpp, descontando a vida em uso. A morte é a transição para state.dead. O fantasma é um estado distinto. Enquanto o jogador estiver morto ou em resgate, o apelido fica vermelho e riscado. O horário da morte permanece em HUD1 por compatibilidade e fica oculto na lista. A entrada na sessão pode ativar o salto do ícone e não recebe uma legenda.

O painel usa 82% da escala original. O texto tem contorno e o fundo é transparente. Na v22, PortraitMotion anima cada retrato com um balanço de 1,65 s. RowMotion usa o tempo local em milissegundos para animar o apelido na queda e na volta. O risco aparece da esquerda para a direita, inclusive nos nomes com acentos. Morte e resgate contam como uma queda. Vidas e cronômetro ficam fixos.

SessionHud::Welcome identifica uma nova sessão do parceiro e aciona o som só quando a lista fica visível. A linha desliza por 540 ms. Pausas, reaparecimentos e falhas breves de conexão não repetem o aviso. O efeito fornecido foi convertido para PCM mono de 48 kHz, sem metadados. O arquivo SessionArt/Join.s16le entra no executável via #embed. SessionSounds mistura o efeito aos dois canais antes da saída SDL, com volume de efeitos, silêncio e volume geral. Para verificar a entrada, rode link_test.cpp e procure uma única linha “welcome sound queued” por sessão de teste nos logs de cada instância.

Na v23, SessionHud::PartnerFell observa apenas a linha do parceiro quando DrawSession desenha a lista. O mesmo estado Down controla a animação e o aviso. A primeira leitura da sessão é silenciosa. Um pacote ausente não rearma o efeito. A passagem de morte para resgate conta como uma só queda. SessionArt/Death.s16le contém o WAV fornecido convertido para PCM mono de 48 kHz. O aviso usa 55% do volume de efeitos e tem reprodução independente do som de entrada. Teste uma morte na praia e um resgate com os papéis invertidos. A gravação de quem caiu deve conter apenas os sons normais.

SessionHud.h e coop_link.h transportam HUD1, com 20 bytes de dados no canal autenticado por sessão, ID de destinatário e sequência própria. O envio ocorre nas mudanças e a cada 600 ms. Após 2,4 s sem HUD1, a lista usa a skin ou pose conhecida e omite as vidas do parceiro. O painel só lê informações de jogo. Nunca escreve as vidas recebidas na partida.

Os três PNGs e a fonte OTF fornecidos para esta instalação ficam em native/coop/SessionArt e entram no executável pelo recurso #embed do Clang usado no port. A SDL 3.4 lê os retratos na primeira utilização. Nos apelidos, a fonte N. Tranced usa Fredoka Bold para letras acentuadas e sublinhado ausentes. SessionName usa a variante local de Crash Bandicoot 2: N-Tranced de Daymarius apenas para S e s. Os recortes laterais foram abertos para melhorar a leitura no HUD. A licença CC BY 3.0 acompanha a fonte em SessionArt/NTranced-Daymarius-license.txt. O pacote não precisa de uma pasta de fontes adicional. Para testar, use link_test.cpp e compare as duas telas após trocar skins no F2, morrer, reaparecer e entrar como fantasma durante uma luta. TWIN_COOP_TAG_SHOT na execução headless permite verificar a posição da lista.

## Testes

No Radmin VPN, o launcher detecta o adaptador ativo pelo nome ou descrição e passa seu endereço em CTCOOP_RADMIN_IP. O jogo vincula o socket UDP explicitamente a esse endereço local quando o parceiro está na faixa 26.x.x.x. As outras redes continuam usando o roteamento padrão do Windows.

```powershell
clang++ -std=gnu++2c -static native/coop/link_test.cpp -lws2_32 -lbcrypt -o build/link_test.exe
.\build\link_test.exe
$sdl = (Get-Item build/native/deps/SDL3-*/x86_64-w64-mingw32).FullName
clang++ -std=gnu++2c -O2 -static -I "$sdl/include" native/coop/chat_input_test.cpp "$sdl/lib/libSDL3.dll.a" -o build/native/cmake/chat_input_test.exe
.\build\native\cmake\chat_input_test.exe
clang++ -std=gnu++2c -O2 -static native/coop/playback_test.cpp -lws2_32 -lbcrypt -o build/playback_test.exe
.\build\playback_test.exe
python native/coop/smoke.py (Get-Item ..\*.iso).FullName
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --spins
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --seam
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --audio
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --steps
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --grass
python native/coop/intro_test.py (Get-Item ..\*.iso).FullName
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --slides
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --crates
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --wood
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --tnt
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --tnt-far
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --tnt-both
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --bridge
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --bridge-host
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --nitro
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --detonator
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --detonator-host
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --chain
python native/coop/smoke.py (Get-Item ..\*.iso).FullName --chain-host
python native/coop/idle_test.py (Get-Item ..\*.iso).FullName
python native/coop/idle_test.py (Get-Item ..\*.iso).FullName --motion
.\build\LauncherCheck.exe (Get-Item ..\*.iso).FullName
.\build\LauncherCheck.exe (Get-Item ..\*.iso).FullName --radmin
```

O teste do protocolo UDP roda localmente. O smoke.py executa duas instâncias sem janela na praia. Com --spins, cada jogador gira três vezes enquanto o outro fica parado. O teste exige que os dois PCs desenhem as duas combinações dos modelos 0 e 1 e que o anfitrião receba Wumpa. O LauncherCheck renderiza as abas, verifica a validação de campos e repete o teste da praia usando as configurações criadas pela interface. As capturas e logs ficam em build.

O último comando usa o endereço do Radmin ativo nas duas instâncias. O anfitrião chega à praia antes de o parceiro conectar. O teste confere se o processo do anfitrião foi preservado e verifica a renderização dos dois jogadores e a recepção de Wumpa. Acrescente --early para conectar durante a inicialização ou --cancel para testar o fechamento da sala sem fechar a partida. A comunicação entre dois PCs distantes requer verificação separada.

Com --seam, o teste verifica se o parceiro é desenhado através da passagem entre Beach e HubA. O idle_test.py simula um parceiro parado na praia com perda de fragmentos, poses vazias, pausa e desconexão seguida de retorno. Ele verifica os eventos de diagnóstico e o prazo para retirar uma pose antiga.

O playback_test cobre envios com taxas de quadros diferentes, rotações próximas de 180 graus, mudanças de área, modelo, sessão e teleporte. Também verifica se o esqueleto continua avançando a 60 Hz com uma fonte regular de 20, 30 ou 60 poses por segundo. Com --motion, o idle_test.py devolve metade das poses com deslocamento lateral e confere as taxas no log do jogo.

Com `--audio`, os dois jogos alternam pulos e giros. O teste cruza as ações locais com as reproduções do outro lado, confere a presença de amostras com pico positivo nas vozes correspondentes e verifica a saída estéreo em cada pasta temporária. A captura de áudio é exclusiva do teste. O `link_test` cobre reenvio, repetição, pausa, expiração, valores inválidos e pacotes sem espaço livre.

Com `--crates`, os jogadores quebram caixas de madeira distintas na praia. O convidado pousa onde o anfitrião quebrou a primeira caixa, espera ela voltar e pousa de novo. O teste confere as duas direções, os prazos independentes de 6 segundos, a quebra depois da volta e a ausência de retorno para quem quebrou. O teste de protocolo inclui perdas, duplicatas, reordenação, quebra simultânea e reentrada.

Com `--steps`, os jogadores alternam corridas na praia. Com `--grass`, correm na grama. Os testes comparam o piso, a posição horizontal e o número de cada passada recebida com a original, conferem a saída do mixer e exigem um emissor de poeira por contato na areia e nenhum nos demais pisos.

Com `--slides`, cada jogador agacha parado, corre e faz dois arrastões. O teste verifica se cada PC enviou duas vezes o efeito PAL `0x8b` e reproduziu quatro arrastões ao todo, incluindo os dois do parceiro. Também confere o áudio gerado pelo jogo para cada evento remoto.

Os testes de explosão comparam a vida antes e depois do impacto, a criação de três emissores e a sequência de contagem da TNT. Em `--tnt-both` os dois jogadores pisam na mesma caixa em sequência. Em `--tnt-far` o convidado fica fora do alcance. O teste `--wood` verifica o desenho dos estilhaços e a quebra da caixa restaurada.

Com `--bridge`, o convidado ativa a TNT da praia e o anfitrião pousa no tronco. Com `--bridge-host`, os papéis se invertem. O teste confirma os dois contatos com a árvore, a vida de quem ficou longe, a volta da caixa e a altura do personagem sobre o tronco. Sem o contato, ele cai até a areia.

Em `--nitro-switch`, um jogador pisa na caixa verde com ! de CortThro. O teste exige um acionamento pela rede, os dois interruptores em metal e 16 sons de explosão por PC. Em `--crystals`, o jogador toca os três cristais de CrysCave. O teste compara os impactos, a ordem das notas emitidas pelo jogo e o áudio da plataforma. Use `--as-host` para inverter os papéis em cada teste.

Em `--detonator`, o parceiro pisa no detonador em HubB e o host atravessa o tronco depois das três Nitros. Em `--chain`, o parceiro ativa a TNT de HighPath e se afasta antes da explosão. O teste confere as seis Nitros, suas posições, o retorno e a ausência de eventos duplicados. As variantes com sufixo `-host` invertem os papéis. Em testes locais com `TWIN_SWEEP_LEVEL` e endereço 127.0.0.1, os jogos usam UDP 41365 e 41366.

## Entrada nas lutas contra chefes

Os dois PCs precisam da mesma atualização. O primeiro jogador pode se movimentar durante a espera no círculo. Depois de confirmada a dupla, a apresentação começa. Quem pular a cena espera o outro terminar antes do combate. O chat continua disponível.

- Na entrada, ExecuteLevel em behaviours.cpp mantém o sub-roteiro da apresentação no início enquanto HoldBossDirector aguarda os jogadores. O Mecha-Bandicoot também usa esse ponto para coordenar os ataques descritos abaixo. A arena de Cortex usa o centro da plataforma PAL. Nos outros roteiros identificados, a primeira chegada define o centro e o anfitrião resolve chegadas simultâneas.
- BossCircle.h e coop_link.h usam mensagens autenticadas BCR1 com sequência, área, centro, número de entrada e confirmação do parceiro. Sair, pausar ou morrer cancela a presença. Cada lado precisa permanecer 240 ms dentro do raio de 2,25 unidades e confirmar a entrada atual do outro. O círculo só é ativado entre versões compatíveis. A espera anterior continua disponível como fallback para roteiros sem um sub-roteiro reconhecido ou versões sem BCR1.
- ProjectBossRing projeta o plano do chão com a câmera da fase. BossRingView.h guarda os dados para o HUD. DrawBossRing em overlayrender.cpp desenha o anel e atenua o brilho sobre os dois personagens. A projeção usa a altura do centro e pode atravessar obstáculos em terrenos irregulares.
- O teste boss_test.py --case circle aplica o analógico do jogo para tirar o anfitrião do círculo e retornar após a chegada do convidado. Confira no log se o estado 13 aparece somente após a segunda entrada e a confirmação da dupla.

- Em commandsgame.cpp, DeferBossIntro identifica o roteiro PAL antes de StartCutscene. O jogo registra o diretor e adia a transição para o estado 13. ResumeBossIntro usa apenas a duração guardada. A lista cobre Cortex e Mecha-Bandicoot, Tikimon, Henchmania, Dingodile, Uka Uka, Madame Amberly e Evil Twins. Em gamecontroller.cpp, Playing mantém a pausa dos relógios. PlayHealth também cobre entradas diretas.
- BossGate.h e coop_link.h mantêm duas confirmações autenticadas e independentes por sessão, arena e visita. BSI1 libera a apresentação e BSS1 libera o combate. Repetir a confirmação após a liberação cobre pacotes perdidos. Sem BSI1 a versão anterior mantém o comportamento dela. O limite de 8 segundos sem sinal conta no mínimo a partir da chegada para a apresentação. Jogar sozinho dispensa a espera.
- A placa é desenhada com texto nativo sobre uma textura transparente gerada por BossBoard.h e armazenada no cache do renderizador. Em overlay.cpp, DrawBossWait distingue entrada, reconexão e início do combate.
- Rode link_test.cpp e, na árvore preparada, python native/coop/boss_test.py "caminho-do-disco.iso" --case guest. Repita com --case host e --case disconnect. O teste usa o gatilho de proximidade na arena de Cortex. Confira se o estado 13 aparece somente após a liberação. O convidado pula antes do anfitrião no caso guest. Em disconnect o parceiro permanece na praia até sair. Para conferir pela VPN, compare os eventos Boss | de cada PC.

## Vida compartilhada no primeiro Cortex (PAL)

Com ambos atualizados, o anfitrião soma os acertos confirmados nos dois jogos e anuncia o total, limitado a três. CortexLife.h e coop_link.h usam mensagens autenticadas CHP2 por sessão, visita, tentativa e papel. Cada participante retransmite a própria contagem cumulativa ou, no caso do anfitrião, o total. Isso cobre perdas e duplicatas. Versões sem CHP2 continuam com barras independentes.

Em commandsgame.cpp, BossBar identifica a instância pela arena, roteiro 3503, ícone 1122 e barra de três pontos. BossHit conta somente o dano aceito pelo roteiro 3501. Em coop.cpp, CortexFrame solicita uma reação de dano de cada vez por ContactSlot e espera o comando do jogo. Uma reação recebida não gera outro acerto local. A barra em oleg.cpp mostra o total enquanto os roteiros alcançam o mesmo estágio. O teleporte e a reação anterior podem atrasar a transição. A vitória continua usando CBF1. O Mecha-Bandicoot usa MHP1, descrito abaixo.

SpectatingCortex mantém o jogo em movimento enquanto o jogador está como fantasma. characterframe.cpp imobiliza o personagem e pads.cpp interrompe os controles de combate. Uma vitória durante a contagem libera o fantasma. A câmera continua local. A colisão de cada personagem com os ataques também é local.

### Pausa, transições e Mecha-Bandicoot

HoldBossDirector mantém a espera do roteiro quando o círculo já está ativo, inclusive no primeiro quadro ao sair da pausa, antes de Frame identificar o personagem. Na primeira arena, InterceptBossHit bloqueia golpes na espera da vitória e durante a transição com a barra encerrada. O modo de combate com a nova barra encerra essa proteção.

O robô habilita a barra de sete pontos no roteiro 3751 com o ícone 1025. MechaLife em CortexLife.h e coop_link.h envia MHP1 autenticado com as duas visitas, a tentativa e os acertos locais acumulados por parte. Cada lado soma as contribuições e limita a dois pontos da serra, dois dos foguetes e três do corpo. O jogo aplica o dano do corpo depois das duas armas. RobotImpact verifica o objeto local e sua tabela de gatilhos antes de enfileirar a mensagem nativa 105, 106 ou 59. BossHit conta o dano confirmado pelo roteiro 3753 uma vez e exclui o golpe replicado do próximo envio. Os dois jogos precisam entender MHP1 para compartilhar os acertos.

Use boss_test.py --case pause para sair do círculo, pausar, voltar e aguardar o parceiro. Em --case mecha, o anfitrião derrota Cortex e o convidado atinge os três componentes do robô. O teste usa mensagens de impacto simuladas com TWIN_HOP, compara as sete reações, verifica a recuperação do fantasma, aplica contatos fatais após as vitórias e confere a entrada na caverna.

### Movimento e ataques do Mecha-Bandicoot

Na troca de chefe, CortexBattle em coop_link.h limpa a sequência, os alvos e os objetos do Cortex. O robô usa MBA1, com a mesma estrutura de 764 bytes de CBA1 e identificação distinta. O anfitrião envia a posição, a rotação e o alvo. A mira usa o jogador ativo e troca de alvo quando alguém vira fantasma. MechaFocus em conditionchecks.cpp também usa esse alvo ao verificar se o robô já está virado para o jogador. O campo phase identifica os danos aplicados a cada arma e ao corpo. Barras de mesmo tamanho com partes diferentes não sincronizam os projéteis.

HoldMecha coordena a entrada nos roteiros PAL de salto (3809), mísseis (3781), serra (3783) e tiro carregado (3925). Os 16 bits altos de wave numeram os movimentos da fase, distinguindo rajadas consecutivas. Os 16 bits baixos identificam a ação local. Os dois jogos comparam o movimento antes de liberar o primeiro quadro. A espera dura até 350 ms, ou até 6 s no primeiro salto para acomodar tempos de retorno diferentes após uma derrota. Sem mensagens recentes por 600 ms, ou em versões sem MBA1, o roteiro segue localmente. Nenhum pacote escolhe um comando a executar.

ArenaFrame corrige a transformação do robô 626 no convidado e associa os mísseis 628 e tiros 600 por movimento e ordem. Os braços continuam presos ao modelo local. Só o projétil em voo no roteiro de origem é corrigido. Colisões, desvios, rebatidas e as animações continuam locais. A sincronização de dano continua em MHP1. Uma perda longa de conexão ou tempos de simulação muito diferentes podem separar os dois roteiros.

Use boss_test.py --case robot para posicionar os jogadores em lados opostos e conferir as duas rajadas, a serra, o tiro carregado e a posição do robô. Use --case retry para provocar uma derrota e comparar os dois saltos após o reinício. O teste --case mecha verifica a transição até a entrada efetiva em Tunnel01. O trecho de rolagem sem controle depois da entrada fica fora da verificação.

### Movimento e ataques na primeira arena

CortexBattle.h e coop_link.h usam datagramas CBA1 de 764 bytes, autenticados e vinculados aos dois jogadores, à visita e à tentativa. O convidado informa a própria posição e disponibilidade. O anfitrião escolhe o alvo a cada 4,7 segundos, redireciona a mira se alguém cair e envia a posição escolhida. Os comandos de foco e movimento conservam os deslocamentos do roteiro. ArenaFrame replica posição e rotação do chefe e dos objetos da mesma fase, incluindo prancha, mira, bombas já soltas e tiro carregado. A correção fica suspensa na reação a dano e após 600 ms sem mensagem válida. Cada jogo ainda executa os próprios roteiros, então o início das animações, os teleportes e as colisões podem divergir.

O anfitrião registra origem e destino de cada laser no disparo. O pacote contém os seis mais recentes. O convidado usa o comando de disparo do próprio roteiro e pode recuperar uma perda isolada. Em atrasos maiores, descarta tiros antigos para evitar uma rajada acumulada. O pacote não contém referências à memória do jogo. Sem CBA1 válido, o jogo mantém os ataques locais.

Use boss_test.py --case arena para comparar os lasers com movimento e salto por controle simulado. O teste confere os dois alvos, os números dos disparos e as trajetórias registradas pelos dois motores. Uma colisão pode remover o laser antes de registrar a trajetória. Use --case bombs para avançar com golpes alternados e comparar a sequência de bombas. O passo battle em TWIN_HOP aguarda a troca de mensagens da arena antes dos golpes de teste.

Rode link_test.cpp para verificar a soma de golpes simultâneos e a rejeição de pacotes duplicados, antigos, de outra tentativa ou de outro papel. Use boss_test.py --case shared para alternar golpes entre convidado, anfitrião e convidado. Confira as duas sequências de vida 2, 1, 0 e a liberação da vitória. O caso --case finish testa os três acertos pelo anfitrião. Em --case finish-loss o convidado cai antes da vitória. Em --case rescue o anfitrião acompanha um acerto durante os 10 segundos. O comando de teste lethal de TWIN_HOP dispara o contato fatal do personagem durante a simulação.

## Sobrevivência e morte em dupla nos chefes

Com os dois PCs atualizados na mesma arena, um golpe fatal contra o jogador controlado inicia a contagem de 10 segundos. A chamada a InterceptBossHit em characterstate.cpp suspende a morte antes do gasto da vida. Fora das lutas compartilhadas do primeiro Cortex e do Mecha-Bandicoot, o jogo de quem caiu fica parado enquanto o parceiro continua lutando. A queda é indicada apenas na lista da sessão, sem marcador na arena. Se a queda ocorreu longe do chão, o jogo tenta usar a última posição em terra firme. Só a entrada da luta usa o círculo.

BossRescue.h e coop_link.h usam mensagens RSV2 autenticadas por sessão, visita e tentativa. O parceiro vivo confirma o identificador da queda enquanto o outro está no chão, em qualquer posição da arena. O relógio de quem caiu determina o retorno automático aos 10 segundos se a confirmação estiver atualizada. A mesma contagem vale durante a espera pela vitória. Quem volta ganha 2 segundos de proteção e mantém suas vidas. Versões com RSV1 não ativam a sobrevivência.

Se ambos caírem durante a contagem, BossDeathFrame em coop.cpp dispara o contato fatal e a confirmação de morte CBD1 de BossDeaths.h. O roteiro em commandsgame.cpp preserva a última vida nessa tentativa. Cada jogo usa o próprio checkpoint e a própria contagem de vidas. Perder uma máscara sem morrer não inicia a contagem. Fora do combate contra chefes, as mortes continuam individuais.

Rode link_test.cpp para conferir o prazo, a proteção, a rejeição de confirmações antigas e a queda dos dois. Em boss_test.py, use --case rescue para medir o tempo até voltar sem perder vida e --case death para conferir uma tentativa perdida. Use --case rescue-guest para inverter os papéis. Os dois testes simulam a queda de um jogador e um acerto no chefe pelo parceiro. TWIN_COOP_RESCUE_SHOT em modo de teste grava revive.png em cada pasta. Confira o nome vermelho e riscado nas duas telas e o cronômetro vermelho na fonte do Crash centralizado acima do nome apenas para quem continua lutando. Confira também a ausência do ícone de fantasma na arena. SessionFrame lê o tempo restante de BossRescue e SessionOverlay.h mostra os segundos arredondados para cima. A cadência pode variar com os movimentos do chefe. O caso --case outside testa uma morte por Nitro na praia. Nos logs dos PCs, compare os eventos Boss | fantasma, resgate e morte e as contagens de vidas e tentativas.

## Espera pela vitória nos chefes

DamageBossCommand em commandsgame.cpp identifica a passagem de vida positiva para zero. BossDefeated em coop.cpp distingue os roteiros da versão PAL. Os danos das fases intermediárias dos Evil Twins e as rodadas iniciais de Henchmania ficam de fora. Cortex e Mecha-Bandicoot usam roteiros separados, mesmo dentro da mesma arena.

BossFinish.h e coop_link.h trocam mensagens CBF1 autenticadas. A sessão, as duas visitas e a contagem de mortes identificam a tentativa. Antes de prosseguir, cada jogo confirma que o outro venceu o mesmo chefe e recebeu sua vitória. A confirmação continua sendo enviada durante a saída. A espera usa a pausa da entrada. A morte em dupla interrompe a espera e invalida as mensagens da tentativa anterior. Sem sinal por oito segundos, a espera termina. Um parceiro antigo sem CBF1 não ativa a espera de vitória.

Confira os eventos de vitória e liberação nas duas instâncias. A cadência dos testes depende dos quadros da simulação.

## Cortex de cada jogador

O jogo mantém o próprio Cortex em cada PC. Quando Crash está ligado a ele por CharacterLink ou no mesmo veículo (Rollerbrawl ou Humiliskate), o mod captura o segundo modelo antes do desenho local. No arremesso, a ligação termina antes do movimento. A captura continua para a mesma instância pelos estados AttackThrownFromSpin e AttackThrownFromJump. O modelo PAL é o 84, com 50 articulações. A skin selecionada pelo parceiro afeta só o personagem principal.

O pacote adicional usa CompanionMagic, a mesma sessão, assinatura e sequência da pose principal. O receptor monta e interpola a segunda pose separadamente. A posição é relativa à posição do jogador no mesmo envio, para que a prancha não fique para trás. O encerramento é repetido três vezes. A pose expira após 650 ms sem atualização, salvo na pausa confirmada. A troca de área ou sessão limpa a reprodução. Não há segunda simulação de colisões, eventos ou coleta de itens.

Na árvore preparada, execute `python native/coop/cortex_test.py "caminho-do-disco.iso"`. Os casos `--case throw`, `--case board` e `--case idle` usam dois jogos locais isolados. Confira em ambos os logs a captura e o desenho do Cortex na dupla, a saída após o arremesso e a ausência de cópias para um Cortex solto. O teste de prancha inclui a cena inicial de Slip Slide Icecapades.

## Noclip do anfitrião

O quarto item da página inicial alterna o voo. O convidado permanece na lista de skins. A autorização é conferida na escolha, em AdminFrame e na execução de Fly. A sala aberta já permite usar a opção antes da conexão do parceiro.

O controle em pads.cpp lê o analógico esquerdo, pulo e agachamento, além de Espaço e Ctrl. O voo chega a 24 unidades por segundo. W e S seguem a inclinação da visão. O deslocamento lateral permanece horizontal. O mouse usa o movimento relativo sem a aceleração do analógico. O analógico direito também controla a visão. No voo a pé, CharacterAgent::Frame aplica o deslocamento ao jogador local e pula a etapa normal de colisão e gravidade. Durante o chat e o F2 a posição fica fixa. O envio da pose segue pelo protocolo da v20. Não há estado de voo replicado nem permissão de voo para o convidado.

A primeira pessoa usa uma câmera temporária em renderer.cpp, 1,35 unidade acima da posição do jogador. A projeção e o desenho da cena usam a mesma posição. A câmera normal continua independente. O modelo local fica oculto depois da captura da pose e volta ao desligar. A opção de sensibilidade do mouse continua valendo.

Para testar, use a praia, suba, solte os controles e confira se a altura fica estável. Cruze um obstáculo, desça e desligue em espaço livre. Confira a queda e a colisão no chão. Valide a posição recebida no segundo jogo, o acesso do convidado às quatro skins e o estado do modo de caminhada depois de usar Ctrl. Evite descarregar uma área em voo.

## F2, mouse e skins

O F2 abre o menu da sala para o anfitrião e o seletor de skins para o convidado. A interface usa as coordenadas de referência do overlay. O jogo suspende a captura relativa e as ações dos botões do mouse durante a navegação. O botão direito volta e a roda percorre a lista.

Os dois lados transmitem apenas a opção de aparência, de 0 a 3, em mensagens autenticadas e periódicas. O modelo da simulação e as matrizes da pose original seguem inalterados. Cada PC lê os recursos gráficos do próprio disco PAL e confere o conjunto antes de carregá-lo. `SkinModel.h` usa os identificadores de articulações para aplicar a pose ao esqueleto escolhido. O giro de uma articulação recebe uma pose própria. A aparência fica em memória durante a sessão.

Para testar, escolha skins diferentes na praia, confira os dois lados durante salto e giro, alterne para a aparência original e teste uma mudança de fase. O teste `link_test.cpp` cobre as escolhas independentes e a restauração da aparência original. `chat_input_test.cpp` cobre o acesso do convidado, cliques e confirmação.

Na v20, a pose preserva o deslocamento da bacia em relação à raiz e compensa a altura do pé mais baixo conforme a proporção das pernas. Os braços e as pernas seguem a direção dos segmentos do modelo de origem. No giro, a rotação vem da matriz de uma articulação que já viaja na pose. Cada jogador tem um estado de transição independente, com tempo medido no relógio do personagem. Para conferir a saída do giro, alterne entre corrida e ataque e repita o teste no ar. Verifique também a volta ao controle após uma pausa.

## Teleporte do anfitrião

O F2 usa o papel local de anfitrião definido ao abrir a sala. `AdminMenu.h` trata a navegação, `ChatInput.h` separa as teclas do chat e do jogo e `AdminOverlay.h` desenha o menu. A sessão continua enquanto o menu está aberto. O convidado não recebe comandos de teleporte.

Em `coop.cpp`, a opção de ir até o parceiro exige uma pose recente. O anfitrião pode se mover no trecho atual ou usar uma passagem para um trecho vizinho carregado. Para outro destino com ponto de entrada conhecido, o jogo pede confirmação e verifica novamente a sessão e a posição do parceiro após o carregamento. Para áreas internas sem acesso direto, use a passagem normal da fase.

Os 16 destinos seguem a ordem do seletor em `ui/levelselect.cpp`. A troca usa `StartHostLevel` e o cartão separado da seleção de fases. Ao testar, verifique o F2 com a sala vazia, com os dois jogadores na mesma área e com cada um em uma fase. Confirme que o convidado continua no lugar e só vê as skins.

## Chat

Durante a partida, T abre a conversa, Enter envia e Esc descarta o rascunho. O anfitrião pode usar o chat enquanto aguarda o parceiro. As mensagens locais ficam fora da fila de envio. Quando o parceiro entra, o rascunho permanece aberto. O jogo continua rodando. O SDL recebe texto UTF-8 e o chat mantém os caracteres imprimíveis da faixa Latin-1 suportada pela interface. O teste de entrada usa uma janela oculta e verifica a captura do teclado até soltar as teclas.

O chat usa o socket UDP da partida. As mensagens e confirmações de 212 bytes têm autenticação HMAC, os identificadores das duas sessões e uma sequência independente da pose. A primeira mensagem pendente é repetida a cada 240 ms até a confirmação ou o limite de 8 segundos. Repetições recebem nova confirmação sem criar outra linha. A memória mantém até 32 mensagens e limpa a conversa na troca de sessão. O conteúdo fica fora dos logs. A autenticação não cifra a conversa.

## Diagnóstico

Cada processo cooperativo cria um arquivo em Logs ao lado do executável. Compare os horários UTC de Host e Parceiro. Os campos em pares seguem a ordem local/remoto. Os tempos em milissegundos indicam a idade do último pacote completo, da pose mantida, do último desenho enviado ao renderizador e da última captura local. O valor -1 indica ausência. As coordenadas se referem à última pose conhecida no espaço de cada trecho. A chamada de desenho não garante que o personagem esteja na frente da câmera. O log registra mudanças de estado, trecho ou modelo e uma amostra a cada cinco segundos.

As linhas Movimento são médias de cinco segundos. O envio conta poses locais completas enviadas. As poses aplicadas são as amostras remotas aproveitadas pelo jogo após a leitura dos pacotes pendentes. Os desenhos contam chamadas de desenho do parceiro, incluindo os quadros interpolados. O atraso visual é a janela de interpolação local e exclui a latência de rede.

## Implementação

- `native/coop/Crates.h` mantém até dez quebras por 500 ms. Cada evento contém um número de sequência, o tipo de objeto e a posição original em oitavos de unidade. Os eventos ocupam dois espaços livres de articulação antes do áudio no último pacote. O receptor descarta o histórico de entrada, ignora repetições e procura uma única caixa ativa no trecho atual.
- O HUD da sessão acompanha a largura da imagem de jogo calculada por `ViewRect`. A entrada lateral usa recorte para preservar as barras pretas.
- A quicada na lagarta PAL (41) usa os efeitos 0x308 e 0x27, com a altura original do som. A pancada de cima e a queda da planta (306) viajam no histórico de interações de 500 ms. O receptor localiza a criatura pela posição inicial no trecho atual e executa o comportamento local, sem reenviar o evento. Não há histórico para quem entrar mais tarde.
- Para testar em duas instâncias, use `smoke.py` com a ISO PAL e uma opção por execução entre `--boing`, `--worm`, `--lever` e `--plant`. Repita com `--as-host` para inverter os papéis. O teste da lagarta verifica o percurso subterrâneo e o segundo buraco em HubB. O teste da planta compara os eventos de HighPath. Para conferir a pose, observe o fim da queda nas duas telas.
- `CrateAnimation` observa a madeira, a explosão e a alavanca do detonador PAL (objeto 802, giro no índice 8 a 2× e pressão no índice 9). O parceiro recebe a ativação da alavanca e as explosões individuais. A distância de oito unidades ao jogador só limita Nitros isoladas. O histórico de 500 ms permite que o detonador acione Nitros distantes e que cada explosão próxima propague a sequência. Os códigos reservados de `CrateSignals.h` indicam cada etapa da contagem da TNT. Uma contagem com perda de pacotes avança após 1250 ms por etapa enquanto a dupla continua no mesmo trecho.
- O jogo receptor usa os modelos, animações e partículas locais. Suspende os eventos da caixa para evitar uma segunda ativação e desliga a colisão ao quebrar. Depois de 680 ms de animação chama `Sleep`. O prazo de 6000 ms para restaurar a mesma instância conta desde a quebra. O mod mantém até 64 prazos e confere o trecho, a posição original e o estado da instância antes de acordá-la.
- `BlastEffects` chama o comando de dano do jogo com a esfera de duas unidades da TNT e da Nitro e o tipo de impacto de explosão, restrito aos personagens. A proteção da máscara e a invencibilidade seguem as configurações locais.
- `SceneryContact` reproduz os contatos aos 100 e 200 ms com os objetos do cenário e as Nitros no raio de cada etapa. Os troncos executam seu próprio comportamento de impacto. Cada Nitro usa a mesma rotina de explosão temporária que recebe as mensagens diretas, para evitar duplicar dano e devolver eventos ao parceiro. A volta da caixa é independente do estado dos objetos atingidos. Não há histórico de cenário para entradas tardias.

- `src/game/commandsnode.cpp` identifica efeitos pontuais do personagem controlado. `native/coop/Effects.h` permite só os IDs de movimento observados no disco PAL. Até cinco eventos são repetidos por 180 ms nos 64 bytes da última articulação livre do último pacote de pose. Se o número de articulações for múltiplo de 16, o pacote usa todo o espaço para movimento. O tamanho do pacote permanece em 1152 bytes.
- `StepTrail` captura os contatos da animação do personagem controlado. Os códigos de passo em `Effects.h` indicam o piso, o tipo de contato e se há som. A cada reenvio, dois bytes livres guardam a posição horizontal do pé em relação à pose, com resolução de 1/64 de unidade. O receptor consulta o próprio disco para escolher o som. Na areia da praia cria uma pegada e aciona o emissor de poeira do jogo. O log `Passos do parceiro` registra contatos e emissores iniciados.
- O receptor ignora o histórico inicial, deduplica pelo número do evento e desconta a idade do evento do atraso de interpolação. Só reproduz efeitos no mesmo trecho ativo. `PlaySoundAtPosition` usa a posição da pose recebida com o deslocamento do pé para os passos, o grupo de efeitos local e 75% do volume original. Essa chamada não passa pelo script de ações. O log `Audio` conta eventos locais, reproduções iniciadas e falhas ao iniciar o som, inclusive por distância.

- `src/platform/native/coop_link.h` usa mensagens autenticadas com HMAC-SHA256, sequência de sessão, validação de matrizes e montagem de poses em blocos de até 16 articulações.
- `src/platform/native/coop.cpp` recebe os pacotes sem bloquear a simulação. Usa o nome do trecho do mapa para verificar se os jogadores compartilham o mesmo espaço. O parceiro é desenhado com o modelo já carregado naquele PC.
- `native/coop/Playback.h` agenda até 60 envios por segundo pelo relógio monotônico. Guarda até oito poses completas e suaviza os tempos de chegada pela sequência recebida. A apresentação usa uma janela de 33 a 65 ms. Interpola posição e escala linearmente e rotações por quatérnios normalizados. Mudanças de modelo, sessão, área e saltos de posição limpam o histórico. A pausa mantém a pose mais recente e os bônus continuam usando os dados recebidos sem espera adicional.
- `src/game/ogi.cpp` captura as matrizes antes que DrawOgi as altere. No fim da fila de desenho, DrawPartner usa memória separada e busca o modelo da pose remota entre os modelos carregados do jogador. Assim o giro de um jogador não exige que o outro gire. A última pose dura até três segundos sem dados. A pausa explícita mantém a pose enquanto há confirmação. Um trecho vizinho usa a transformação da passagem somente se o jogo o desenhou nesse quadro. Os bônus continuam restritos ao mesmo trecho ativo.
- `src/game/commandsgame.cpp` conta coletas locais. A diferença entre contadores sucessivos é aplicada uma vez à fila Wumpa do parceiro. Não há gravação direta em saves.
- `ui/trail.cpp` atualiza a rede por quadro. `ui/fpscounter.cpp` mostra o estado da conexão independentemente da opção de FPS.

## Pular cenas com Espaço

No Windows, a versão Coop carrega as correções de roteiro do port e aceita um toque de Espaço nas cenas da campanha que têm uma saída de roteiro ou avanço rápido permitido. OLEG desenha o aviso com a fonte do disco. A votação e os nicknames usam os mesmos retratos de Crash, Cortex e Nina em SessionOverlay.h. Os vídeos de abertura continuam separados. O atalho funciona mesmo com a opção original de segurar uma tecla desligada.

Solo e modo normal usam 1/1 local. Em uma cena liberada pelo encontro do modo sincronizado, os dois precisam votar. O pacote autenticado inclui a cena e o par de visitas já confirmado pela sala. Cada lado reenvia o voto e a confirmação, inclusive por um curto período após a saída. A perda breve de sinal não aprova o voto. Se a sessão expirar, é preciso apertar Espaço novamente para pular individualmente.

Para testar com perfis isolados, use HighPath em duas instâncias com TWIN_SWEEP_LEVEL e TWIN_SKIP_TEST em segundos. Deixe essa última variável ausente em um lado para conferir que 1/2 mantém a cena sincronizada e que, no modo normal, só o lado que apertou Espaço pula. O teste link_test.cpp verifica votos antigos, sessões, repetição de pacotes e confirmação dos dois lados.

## Modo sincronizado da sala

Somente o anfitrião define a opção em Criar sala. A preferência é local em `User/sync-mode.txt`. O launcher define `CTCOOP_SYNC=1` só para o processo que cria a sala. O convidado confirma a oferta por mensagens autenticadas da sessão. Sem confirmação, ficam as regras normais. Não há espera por parceiro ausente antes da primeira conexão.

A extensão SNC2 da v27 substitui a SNC1 da v26. Sem confirmação de uma versão compatível, a sala usa as regras normais. O identificador da cena combina o trecho do diretor, os grafos do roteiro e a posição de cada estado na lista ligada. A ordem das alocações de memória pode variar entre PCs.

Se os dois diretores estiverem bloqueados em cenas distintas por 1,5 s, cada jogo libera a própria cena sem votação conjunta. Os pacotes seguintes repetem a liberação para a visita correspondente. Esse prazo não se aplica a um parceiro que ainda está a caminho. Para investigar uma espera, confira nos dois logs as linhas de Cena com as chaves, visitas e o tempo de espera.

Cada nova visita exige uma nova confirmação. Só o jogador que chegou vê a contagem na faixa de dicas do jogo. O desenho usa a fonte do disco e preserva o texto e a animação da dica original. O resgate fora dos chefes tem contador próprio de 5 s. A posição de retorno é conferida com a colisão do mapa local. O teste `link_test.cpp` cobre confirmação, repetição, desconexão e queda simultânea. Depois de compilar com `./native/coop/build-launcher.ps1 -Check`, rode `./build/LauncherCheck.exe "caminho-do-disco.iso" --sync` na árvore preparada para testar o launcher com dois jogos e perfis temporários.

## Balões de espera na v31

O balão do personagem e o mini balão do HUD exibem apenas três pontos animados. A largura do balão acima do personagem é de 50 unidades na resolução de referência de 1280 × 720.

O HUD usa o estado de espera já recebido por SNC2. A linha do jogador e a projeção sobre o personagem usam o mesmo relógio para animar os pontos. O desenho é feito em WaitBubble.h. A indicação remota vence após 1,5 s sem dados recentes e não altera o pacote HUD1. A faixa inferior permanece local. Em scene_test.py, os casos together e guest_first verificam a ativação e a retirada do indicador nas duas instâncias com a ordem de chegada invertida.

## Histórico de cenas da sessão

No modo sincronizado, o jogo registra a conclusão de cada cena de campanha em memória quando o diretor termina a cena, inclusive após um pulo válido. O histórico sobrevive a checkpoints e mudanças de área. Um novo parceiro começa sem histórico.

Quando um jogador aguarda uma cena, o parceiro que já a concluiu responde pelo canal autenticado com SCN1, a chave da cena e a visita de quem aguarda. A resposta se repete enquanto houver espera. A confirmação vale também quando os dois já terminaram a cena e só um voltou ao checkpoint. Em uma repetição, o jogo aguarda pelo menos meio segundo para detectar a chegada conjunta. Se os dois morreram, dá até oito segundos a partir da queda da dupla para o outro terminar a animação de morte. Assim que os dois chegam, a cena começa com votação 2/2. Sem confirmação de conclusão, esses prazos não liberam a cena. Entradas de chefe continuam com as barreiras próprias.

Em HubA, três cenas de treino usam o mesmo roteiro 3487, o mesmo estado e o mesmo nome. A chave inclui a posição original do diretor no mapa. O formato de SNC2 e SCN1 foi preservado. Usem a mesma compilação nos dois PCs, pois a v29 original calcula outra chave para esse roteiro.

Para testar com duas instâncias locais PAL, rode `python native/coop/scene_test.py "caminho-do-disco.iso"` na árvore preparada. Use `--case checkpoint` para simular duas cenas diferentes, a morte da dupla e o retorno a uma cena já concluída pelo parceiro. Use `--case replay` para voltar ao primeiro treino de HubA com o parceiro em HubB, `replay_host` para inverter quem morre, `restart` para a queda simultânea e `training` para verificar a espera no treino seguinte. Os demais casos cobrem papéis invertidos, conclusão sem pular, encontro normal, parceiro a caminho, voto único e o primeiro chefe.

## Conexão e resgate nas cavernas

O receptor remonta duas animações consecutivas em paralelo. A presença do parceiro também pode ser confirmada pela posição, pelo HUD1 ou pelo SNC2 da sessão. Quando faltam partes da animação, a última pose completa pode acompanhar uma posição recente do mesmo modelo e trecho. O canal POS1 envia essa posição até dez vezes por segundo. Os eventos de jogo continuam dependendo dos pacotes completos. Nos logs, compare as idades em milissegundos de dados, sync, hud e posicao. O valor -1 indica que ainda não houve recepção.

Em modo sincronizado, a confirmação recente de que a dupla está no mesmo trecho permite iniciar os cinco segundos mesmo durante a troca inicial de confirmações da visita. O retorno exige que o parceiro confirme que sobreviveu a essa queda. O jogo ainda verifica o piso local e a posição recebida. Na bola, o retorno ocorre no checkpoint após o contador. Os chefes mantêm o resgate de dez segundos.

Em field_test.py, use `--case roll` para a bola em Tunnel01 ou `--case tied` para a dupla a pé em NitroCav. Os dois casos verificam o contador no HUD de quem sobreviveu e o tempo até o retorno de quem caiu. Use `--victim host` para inverter os papéis. O teste de rede em link_test.cpp simula fragmentos ausentes ou fora de ordem e perda total de contato.

## Resgate na campanha na v28

Em modo sincronizado, FieldLanding guarda até 24 pontos recentes da mesma visita. O jogo exige sinais de chão por pelo menos 150 ms e confere a posição com a pose recebida. No retorno, testa o piso local no centro e nas quatro bordas, descarta superfícies de dano e verifica o espaço ocupado pelo personagem. Se Crash estiver ligado a Cortex a pé, os dois precisam de apoio. Um golpe fatal em qualquer um inicia o mesmo resgate. O jogo tenta o parceiro, o histórico de quem caiu e por fim o checkpoint. Veículos seguem para o checkpoint. A arena mantém seu próprio resgate.

Para testar o vazio da caverna, a dupla ligada e o parceiro no ar, execute na árvore preparada com o disco PAL. O segundo comando inverte quem cai. Cada execução usa duas instâncias e perfis temporários.

```powershell
python native/coop/field_test.py "caminho-do-disco.iso"
python native/coop/field_test.py "caminho-do-disco.iso" --victim host
```
