# Coop online experimental para Windows

O guia para jogar está em [LEIA-ME.txt](LEIA-ME.txt). A base do projeto é o commit `e9f1a8a` de Crash Twinsanity for Windows 1.4.1. As alterações ficam no código do port e exigem recompilação.

## Compilação

Use a configuração do [port para Windows](../WINDOWS.md) e o disco PAL. Nesta cópia local, as dependências já estão em `build`, o PS2DEV foi configurado em `local.json` e o CMake usa o SDL 3.4.18, o FFmpeg 9.1 LGPL compartilhado e OpenGL. Execute na raiz de Multiplayer no PowerShell.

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

## Inicialização

Na engrenagem, a opção "Pular introdução" salva 1 ou 0 em `User/skip-intro.txt`. O padrão é desligado. O launcher passa `CTCOOP_SKIP_INTRO=1` apenas ao seu próprio processo do jogo. Em `quickstart.cpp`, a opção mantém a inicialização de recursos, troca o destino dos logotipos pelo carregamento do título e abre o menu principal uma única vez. O modo de teste `--quick` continua iniciando uma partida por conta própria.

## Nicknames

O launcher salva o campo em `User/nickname.txt`. A conexão CTP3 usa nomes de até 16 bytes em Latin-1 e inclui os dois nomes nas confirmações da sessão. Os launchers anteriores não são compatíveis. Somente o apelido remoto segue para o jogo, pelo campo no deslocamento 44 do mapeamento do anfitrião ou pela variável `CTCOOP_PARTNER` do convidado. O formato das poses UDP continua igual.

O jogo calcula a posição acima das articulações do parceiro, usa a mesma câmera e transformação que desenham o personagem e entrega uma etiqueta por quadro à interface. A etiqueta respeita as barras laterais e só aparece se a projeção estiver na tela e a menos de 60 unidades da câmera. Como parte da interface, ela pode aparecer sobre obstáculos. O teste do launcher usa nomes diferentes e salva a imagem de cada lado em `host/tag.png` e `guest/tag.png` na pasta do teste.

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

Em `--detonator`, o parceiro pisa no detonador em HubB e o host atravessa o tronco depois das três Nitros. Em `--chain`, o parceiro ativa a TNT de HighPath e se afasta antes da explosão. O teste confere as seis Nitros, suas posições, o retorno e a ausência de eventos duplicados. As variantes com sufixo `-host` invertem os papéis. Em testes locais com `TWIN_SWEEP_LEVEL` e endereço 127.0.0.1, os jogos usam UDP 41365 e 41366.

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
- `CrateAnimation` observa a madeira, a explosão e a alavanca do detonador PAL (objeto 802, animação no índice 9). O parceiro recebe a ativação da alavanca e as explosões individuais. A distância de oito unidades ao jogador só limita Nitros isoladas. O histórico de 500 ms permite que o detonador acione Nitros distantes e que cada explosão próxima propague a sequência. Os códigos reservados de `CrateSignals.h` indicam cada etapa da contagem da TNT. Uma contagem com perda de pacotes avança após 1250 ms por etapa enquanto a dupla continua no mesmo trecho.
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
