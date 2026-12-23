# Twinsanity Coop

Converse em português brasileiro. Ao retomar, identifique se está na distribuição jogável (Jogar-Coop.exe e LEIA-ME.txt), no repositório do mod (prepare.ps1 e coop.patch) ou na árvore preparada do port (native/WINDOWS.md). Confira as alterações locais antes de atualizar arquivos. Não presuma que os dois PCs estão sincronizados.

## Retomada da v32

- Current e OpenReport indicam a v32. O teste isolado com o instalador original da v31 passou, incluindo a reabertura da v32 e a preservação das pastas User e Logs. Confira a release mais recente no GitHub antes de preparar outra.
- Logs do convidado na caverna mostraram intervalos de até 24,3 s sem poses completas. A origem das perdas pela VPN ainda precisa de confirmação nos dois PCs. O receptor aceita fragmentos intercalados, monitora HUD1, SNC2 e posição separadamente e usa POS1 para manter o movimento quando falta a animação completa. O resgate na campanha pode iniciar durante a confirmação da visita no mesmo trecho, mas o retorno ainda exige confirmação de sobrevivência.
- Testes locais com dois jogos PAL em field_test.py passaram em roll e tied com os dois papéis, além de void com queda do host. Confirmados o HUD do sobrevivente e os cinco segundos até o checkpoint na bola ou o retorno em chão firme a pé. Em compilações separadas para teste, a perda de fragmentos reproduziu a falha na v31. A correção resistiu inclusive a 10,6 s sem pacotes principais de pose durante a partida. O executável aplicado usa a recepção normal. Passaram link_test, chat_input_test e a verificação reversa de coop.patch.

## Retomada da v31

- O balão de espera acima do personagem agora mostra apenas três pontos animados, como o mini balão no HUD. WaitBubble.h desenha os pontos e PartnerTag.h ajusta o posicionamento nas bordas. O aviso inferior e a sincronização da v30 continuam iguais. Conferidos os casos together e guest_first em duas instâncias locais, com capturas das duas perspectivas.

## Retomada da v30 em 22/12/2026

- Reproduzido na v29 com dois jogos PAL. Após a primeira cena de treino de HubA, um jogador segue a HubB. O outro morre, renasce dentro do gatilho e fica aguardando. SCN1 agora aceita a confirmação da visita mesmo quando os dois já viram a cena. Os três diretores de treino 3487 usam a posição original para distinguir os gatilhos. Usar a mesma compilação nos dois PCs.
- A chegada conjunta tem prioridade. A repetição individual exige confirmação do parceiro, com margem de 500 ms. Se os dois morrerem, a janela vai até 8 s após a queda da dupla para acomodar animações de morte de durações diferentes. Uma cena inédita não é liberada pelo tempo.
- Testados em duas instâncias locais os casos replay, replay_host, training e restart de native/coop/scene_test.py. Passaram link_test, chat_input_test e a verificação do patch sobre o port base. Também passou checkpoint. Current agora é 30. Ainda falta validar em dois PCs pela VPN.
- WaitBubble.h desenha os balões em pixel art sobre o personagem e na linha do HUD. SessionFrame deriva a espera dos dados SNC2. O protocolo HUD1 continua igual. Capturas locais em dois jogos mostraram as duas perspectivas. Use together e guest_first de scene_test.py para conferir a entrada e a saída da espera. Confira o estado da release no GitHub ao retomar.

## Histórico da v29 em 22/12/2026

- O histórico individual de cenas de campanha vale na mesma sessão, inclusive após checkpoint. O diretor confirma o fim da cena em GameController::EndCutscene. A mensagem SCN1 responde à espera do parceiro pela chave e pela visita no canal autenticado. Somente quem ainda não concluiu a cena recebe 1/1 por esse mecanismo, quando o outro já concluiu. Uma chegada conjunta exige 2/2. A entrada nos chefes, a desconexão e o bloqueio entre dois diretores diferentes conservam as regras anteriores.
- A v28 travou na espera da praia após cada jogador concluir uma cena diferente. Testes PAL locais com duas instâncias da v29 cobriram a inversão de papéis, a morte dos dois com retorno ao checkpoint, o fim natural, a espera sem confirmação, um voto, 2/2 e o primeiro chefe. Para repetir, use native/coop/scene_test.py. Testes de rede, launcher e aplicação do patch passaram. Falta validar em dois PCs pela VPN e nas demais fases.

## Histórico da v28

- O resgate da campanha no modo sincronizado continua em 5 segundos. A dupla a pé pode receber o golpe fatal por qualquer personagem. O jogo valida o piso sob os dois, busca pontos recentes da mesma visita e confirma o pouso. Veículos, falta de piso seguro ou pouso malsucedido levam ao checkpoint. Os chefes mantêm 10 segundos. A extensão de rede continua SNC2.
- Testes PAL com duas instâncias locais no Windows confirmaram o retorno após queda no vazio da NitroCav, o retorno ligado ao Cortex nos dois sentidos, o uso do solo anterior quando o parceiro está no ar e a recuperação no checkpoint. Também passaram a sala pelo launcher, o resgate no chefe, a morte normal fora da arena, os testes do mod e a instalação isolada com chave de teste.
- Para repetir, consulte native/coop/field_test.py e o guia técnico. Em voo de teste que ignora o percurso da caverna e deixa o Cortex solto, ainda houve reinício da fase, também reproduzido na v27 com a sincronização desligada. Não desative os reinícios dos roteiros nativos. Falta validar a campanha em dois PCs pela VPN e a rolagem em veículo. Confira no GitHub se a versão já foi assinada e publicada antes de preparar outra.

## Histórico da v27

- Reproduzido o bloqueio da v26 na praia, no roteiro 3487, variando a distância entre as alocações dos estados em uma compilação de teste. A v27 identifica os estados pela ordem na lista ligada. As duas instâncias entraram na cena com a mesma chave e voltaram a jogar com 2/2 nos dois sentidos. A compilação de distribuição não inclui alterações de alocação.
- A extensão SNC2 exige atualização nos dois lados. Se ambos estiverem bloqueados em cenas diferentes por 1,5 s, cada um continua individualmente. Testado com a praia e High Path. A espera normal por quem ainda não chegou e o resgate continuam. Falta validar em dois PCs.
- O registro de Cena agora inclui chaves, visitas e tempo de espera. Para novas versões, publique os dois nomes do ZIP de atualização conforme RELEASES.md.

## Histórico da v26

- Modo sincronizado opcional somente em Criar sala. O anfitrião configura a sala. Há confirmação pelo protocolo entre os dois jogos, espera nas cenas da campanha e câmera do sobrevivente. O resgate dura 5 s na fase e 10 s nos chefes.
- Em duas instâncias locais, High Path e a introdução da arena aguardaram os dois. Testados retorno junto do parceiro, retorno no solo anterior com parceiro no ar, queda simultânea, morte normal com modo desligado e os 10 s contra Cortex. Falta percorrer todas as cenas e validar em dois PCs.
- A faixa de espera usa os componentes de dica do jogo e a fonte do disco. Só aparece para quem chegou à cena. Testada em High Path com duas instâncias locais, alternando quem chegou primeiro.
- Espaço pula as cenas permitidas da campanha. Solo e sala normal usam 1/1 local. No modo sincronizado os dois precisam votar na mesma visita, com os mesmos retratos dos nicknames do HUD e fonte do disco. Capturas locais de High Path confirmaram Nina e Cortex nos dois lados usando uma janela oculta de teste e skins pré-selecionadas. High Path testado em solo, normal e sincronizado, incluindo um único voto sem liberar a dupla. A introdução do Mecha-Bandicoot avançou com 2/2. Testes de teclado simulados via TWIN_SKIP_TEST e perfis locais. Falta validar em dois PCs e nas demais cenas.
- Usar a v26 nos dois lados. A atualização preserva os nomes Update-26.zip e Atualizacao-Coop-26.zip com conteúdo idêntico para manter a compatibilidade.

## Ponto de retomada da v25

- Em CrysCave, o comportamento 2135 recebe os impactos remotos e o 1711 confirma as notas. Em CortThro, o acionamento do interruptor verde usa o comportamento local da fase. O mod evita reenviar as explosões da mesma cadeia. Os dois precisam estar no mesmo trecho carregado.
- O giro com Cortex preserva a terceira parte do modelo 182 (3632610146). O parceiro usa esse mesmo desenho durante o ataque e volta ao acompanhante separado ao terminar. Conferidos 227 quadros com Nina e Cortex nos testes locais, incluindo anfitrião e convidado em ambas as direções e uma partida sem parceiro.
- Com Nina, o giro com Cortex (modelo 182) usa a rota de ataque da skin 347. Validação local com skin selecionada no teste, sem parceiro e nos dois sentidos com um parceiro. O teste verificou o modelo e o ângulo em movimento.
- Testados `smoke.py --crystals` e `--nitro-switch` com e sem `--as-host`, usando executável de teste separado. Os dois lados reproduziram as três notas, os sons da plataforma e as 16 explosões. `link_test.cpp` passou. Falta validar em dois PCs.
- O launcher v25 procura Update-N.zip. Para preservar o salto direto das versões v18 a v24, publique também a cópia idêntica Atualizacao-Coop-N.zip. Ambas usam o mesmo manifesto assinado.

## Histórico da v24

- O launcher grava o último IPv4 de uma conexão bem-sucedida como convidado em User/last-host.txt. O campo continua editável e a conexão exige um clique. O arquivo é local e não deve entrar na distribuição.
- LauncherCheck testa o preenchimento para LAN e Radmin, a troca de abas, a criação de sala e o tratamento de preferências inválidas ou sem permissão de escrita. O executável do jogo é idêntico ao da v23.

## Histórico da v23

- A v23 usa SessionHud::PartnerFell apenas ao desenhar a lista. O som acompanha a mudança do apelido remoto para vermelho e riscado. A primeira leitura é silenciosa. Dados ausentes não contam como retorno. A morte e o resgate usam o mesmo aviso.
- SessionSounds.h substitui JoinSound.h e mistura os dois efeitos de forma independente. Death.s16le é o WAV fornecido em PCM de 48 kHz, mono, sem metadados. O aviso usa 55% do volume de efeitos. O protocolo de rede é o da v22.
- O teste de morte na praia com duas instâncias registrou o aviso só para o anfitrião quando o convidado morreu. No resgate do anfitrião, apenas o convidado ouviu o aviso. A partida entre PCs pela VPN ainda precisa de validação.

## Histórico da v22

- A v22 parte da v21. O painel usa RowMotion e PortraitMotion para animar o retrato, o apelido e o risco da queda. JoinSound.h mistura o efeito de entrada com o áudio do jogo. SessionArt/Join.s16le é áudio mono de 48 kHz sem metadados. TWIN_SYMBOL_SCAN só evita expandir as mídias ao listar símbolos do port.
- Os testes de rede, controles, instalação, morte na praia e resgate passaram em duas instâncias locais. As gravações de áudio da praia confirmaram uma entrada por lado. Na arena, o anfitrião voltou após 10 segundos sem perder vida. O relógio apareceu apenas para o sobrevivente. Ainda falta validar entre PCs pela VPN.

## Histórico da v21

- A [v21](https://github.com/Sunzinhoo/Twinsanity-Coop/releases/tag/v21) foi publicada como Latest no commit 20939f5, com os dois ZIPs do rascunho 489378410 e o manifesto assinado pela chave original da v20. Os quatro hashes publicados foram conferidos. Consulte a release mais recente para saber o que o launcher instala.
- Uma instalação isolada da v20 detectou a v21 no canal público, baixou os três arquivos da atualização e reiniciou sozinha. Os arquivos instalados coincidiram com o pacote da v21. User, Logs e portable.txt foram preservados. Os testes de reversão e rejeição de manifesto e ZIP adulterados passaram.
- O mod usa o port 1.4.1 x64 e disco PAL. Cada PC mantém sua partida e seus saves. Preserve habilidades e colisões locais ao mudar skins. O voo em primeira pessoa e o teleporte são exclusivos do anfitrião.
- A dupla vê o Cortex que acompanha o parceiro. A entrada de chefes usa BossCircle e BossGate. BossRescue controla os 10 segundos. A primeira luta do Cortex e o Mecha-Bandicoot sincronizam dano e ataques. Os impactos continuam locais. Veja as limitações no guia.
- SessionOverlay.h desenha a lista da sessão, usa a variante local de N-Tranced na letra S, marca o jogador caído em vermelho e mostra o cronômetro só ao sobrevivente. O protocolo HUD1 mantém o campo died para compatibilidade. Preserve a assinatura do manifesto e o formato dos pacotes.
- A validação local com duas instâncias PAL cobriu entrada, resgate, morte, retorno, HUD, Cortex e robô. O teste boss_test.py usa perfis isolados também com portable.txt. Falta validar a campanha entre PCs pela VPN e as demais arenas.
- Para distribuição, use o launcher e o canal assinado. Evite criar pacotes manuais por alteração. Não coloque chaves, logs, dados de jogadores, imagens do disco ou arquivos da instalação no Git.

## Onde investigar

- Leia README.md, native/coop/README.md e native/coop/LEIA-ME.txt no repositório. Os caminhos abaixo são relativos à raiz do código.
- Launcher C# e WPF em native/coop/Launcher.cs e Launcher.xaml. Pairing.cs e HostRoom.cs cuidam da entrada na sala por TCP 52568. A sala aceita o primeiro parceiro que concluir a negociação. Teste em rede de confiança.
- Integração C++ em src/platform/native/coop.cpp, coop.h e coop_link.h. Para mudanças de rede, confira os dois lados do protocolo, incluindo o envio de poses por UDP. Use a mesma versão nos dois PCs.
- Em native/coop, consulte Playback.h para reprodução remota, AdminMenu.h e AdminOverlay.h para F2, Crates.h e CrateSignals.h para caixas. Eventos de caixas compartilham espaço no pacote de poses. Verifique a disposição dos campos antes de alterá-los.

## Desenvolvimento e validação

1. Mantenha o código separado da instalação jogável. Na raiz do mod, com Git disponível, execute `./prepare.ps1 -Destination ../Twinsanity-Build` para um destino novo. O script fixa o port em e9f1a8aca7938058f42fd521500de45fa57011fd, aplica coop.patch e copia os arquivos do mod.
2. Na árvore preparada, configure o ambiente conforme native/WINDOWS.md e native/coop/README.md. Verifique as dependências locais. Depois rode `cmake --build build/native/cmake -- -j5` e `./native/coop/build-launcher.ps1 -Check`.
3. Rode os testes pertinentes da seção Testes do guia técnico, incluindo link_test.cpp para rede e chat_input_test.cpp para entrada de chat. Para validar skins, teste nos dois PCs a troca pelo F2, corrida, salto, aterrissagem, giro e persistência ao mudar de fase. Registre o que foi realmente testado.
4. Para reproduzir falhas, compare os logs Host e Parceiro da mesma sessão em Logs, alinhando horário UTC, área e ação. Movimento ajuda a separar envio, recepção e desenho. Caixa, Explosao e Cenario ajudam a rastrear eventos.
5. Se editar a árvore preparada, traga as mudanças de volta ao repositório do mod. Atualize coop.patch para arquivos rastreados do port base e copie separadamente os arquivos próprios do mod. Confira a aplicação em um destino novo.
6. Para publicar, siga RELEASES.md e confira Current em native/coop/Update.cs. Preserve a verificação de assinatura e SHA-256. A atualização substitui apenas os dois executáveis e LEIA-ME.txt. Preserve User, portable.txt, Logs e o disco. Não versione a imagem do jogo, saves, dados locais ou chaves privadas.

## Continuidade entre computadores

Ao concluir uma etapa relevante, atualize o ponto de retomada com a versão, decisões, testes executados e pendências confirmadas. Para compartilhar este guia pelo Git, mantenha AGENTS.md na raiz do repositório do mod. O prepare.ps1 da v20 não o copia para a árvore preparada. Consulte o guia original ao trabalhar nela.
