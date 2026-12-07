# Rio E-Ink 🌦️

Painel meteorológico autônomo em papel eletrônico para a cidade do Rio de Janeiro, com foco na **Grande Tijuca (Tijuca/Vila Isabel)**. Desenvolvido para a placa TRMNL BYOD 7,5″, funciona diretamente no ESP32-S3, sem o serviço de assinatura TRMNL, conta meteorológica ou celular permanentemente conectado. Desde a 1.6.0, há um servidor local opcional de gerenciamento (Rio E-Ink Hub), sem dependência para a previsão.

**Última versão compilada e publicada: 1.6.0 (4 níveis de cinza)** · **05/12/2026** · Firmware compilado e testes automatizados aprovados.

- [Baixar instalador Windows 1.6.0](https://github.com/sigin/Rio-EInk/actions/runs/47579619278/artifacts/15958150754)
- [Compilação e validação desta versão](https://github.com/sigin/Rio-EInk/actions/runs/47579619278)
- [Compose pronto para importar no CasaOS (GHCR)](hub/docker-compose.casaos.yml)
- [Action de publicação do Hub (AMD64/ARM64)](https://github.com/sigin/Rio-EInk/actions/workflows/publish-hub.yml)
- [Baixar Rio E-Ink Hub 1.0 para CasaOS (build local)](https://github.com/sigin/Rio-EInk/actions/runs/47579619278/artifacts/15958100352)
- [Documentação de instalação e pareamento do Hub](hub/README.md)
- [Instruções do atualizador](updates/1.6.0/Windows/LEIA-ME.txt)
- [Análise histórica de horários de chuva](https://github.com/sigin/Rio-EInk/actions/runs/47564894147)
- [Código da política adaptativa](updates/1.4.4/RioEink/Adaptive.h)

> **Atenção:** o ZIP da versão 1.6.0 é um **atualizador** para placas compatíveis que já tenham o Rio E-Ink instalado. Não é uma imagem de flash completa para uma placa de fábrica. O dispositivo não foi fisicamente testado pelo processo de compilação automatizado. A previsão é informativa, não substitui alertas oficiais.

## Sumário

- [O painel](#o-painel)
- [Avisos locais — 1.5.0](#avisos-locais--150)
- [Hardware e compatibilidade](#hardware-e-compatibilidade)
- [Instalação e configuração](#instalação-e-configuração)
- [Rio E-Ink Hub — CasaOS](#rio-e-ink-hub--casaos)
- [Como a previsão é calculada](#como-a-previsão-é-calculada)
- [Periodicidade adaptativa](#periodicidade-adaptativa)
- [Análises históricas](#análises-históricas)
- [Maracanã e Flamengo](#maracanã-e-flamengo)
- [Bateria, cache e tolerância a falhas](#bateria-cache-e-tolerância-a-falhas)
- [Diagnóstico e manutenção](#diagnóstico-e-manutenção)
- [Código-fonte e compilação](#código-fonte-e-compilação)
- [Histórico das versões](#histórico-das-versões)
- [Limitações e créditos](#limitações-e-créditos)

## O painel

O desenho privilegia a leitura à distância, o baixo consumo e a simplicidade. O firmware renderiza tudo localmente em **800 × 480 pixels**, com quatro tons (preto, cinza escuro, cinza claro e branco), tipografia suavizada e imagens integradas ao fundo.

| Área da tela | Conteúdo |
| --- | --- |
| Cabeçalho | Rio de Janeiro, data, ícone do Maracanã quando aplicável, ícone de bateria baixa e até três avisos locais na 1.5.0. |
| Hoje | Temperatura máxima em destaque, mínima, condição do tempo, probabilidade e volume de chuva, umidade mínima/máxima, informação de chuva já medida ou risco local. |
| Ilustração | Paisagem original inspirada no Rio, adaptada às condições meteorológicas. |
| Amanhã | Previsão com ícone maior, temperaturas e informações de chuva. |
| Cinco dias seguintes | Visão compacta com ícones e temperaturas, probabilidade e volume de chuva quando houver dados/espaço. |

Não há índice UV, nascer/pôr do sol, logotipos de provedores, agenda textual de futebol ou horário da última atualização na tela normal. “Dados anteriores” só aparece quando a previsão exibida está em cache e ficou desatualizada.

### Ilustrações

São **108 cenas (12 coleções × 9 condições climáticas)** na flash, sem baixar imagens pela internet: céu limpo, sol e nuvens, nublado, neblina, garoa, chuva, pancadas, chuva forte e trovoadas. A escolha da coleção é determinística pela data, passando pelas 12 coleções em 12 dias; várias consultas ou resets no mesmo dia não trocam a coleção. A condição meteorológica seleciona a variação dentro dela.

As cenas têm dois bits por pixel, são comprimidas individualmente sem perdas com zlib e descomprimidas na renderização. As fontes e ícones são rasterizados em quatro níveis de cinza. O desenho considera a resolução nativa, sem simular cinza apenas por pontilhado monocromático. A atualização física é de tela inteira com waveform de quatro cinzas; **não utiliza atualização parcial em cinza**.

## Avisos locais — 1.5.0

O cabeçalho pode apresentar até três avisos concisos, com pequenos ícones monocromáticos e texto; sem aviso, conserva o desenho original. Desde a 1.5.2, os ícones ocupam uma única coluna vertical e os textos começam na mesma posição. O conjunto é posicionado o mais à direita possível (até x=772, calculado pelo texto mais comprido); recua automaticamente quando aparecem o ícone do Maracanã, da bateria ou o indicador de dados anteriores, sem modificar a tipografia, as ilustrações ou a lógica de consultas. O jogo de hoje do Flamengo no Maracanã permanece apenas um ícone, com aviso textual de amanhã quando a mesma agenda confirma. A seleção prioriza alertas graves, serviços essenciais, Grande Tijuca e eventos de hoje, antes dos de amanhã. Os dados são separados da previsão e não interferem na sua validação.

| Módulo | Fonte e filtro |
| --- | --- |
| Tempo severo | INMET `avisos/ativos`, município IBGE 3304557, início, término, gravidade e cancelamento; inclui temporais, chuva intensa, vento, umidade baixa, frio. COR somente quando notifica alagamentos/deslizamentos em áreas relevantes; previsão de umidade/queda de máxima em condições incomuns. |
| Risco modelado de chuva | Hoje e amanhã: aviso de possível volume diário de 20 mm ou mais quando a proporção ponderada dos membros de ensemble que atingem esse volume é pelo menos 20%; ou quando dois modelos determinísticos corroboram pelo menos 20 mm em outra área de referência, mas a estimativa central local é menor que 20 mm. O aviso indica o bairro ou a probabilidade modelada, sem substituir o volume local. Não equivale a alerta oficial do INMET, que tem prioridade. |
| Estágio e calor | Boletins COR de mudança de estágio e protocolo de calor, tempo de publicação conhecido; níveis 3+; estágio 2 apenas se Grande Tijuca for explicitamente citada. |
| Trânsito, eventos e metrô | Boletins do COR, com datas explícitas e filtro de bairros/vias: Tijuca, Vila Isabel, Maracanã, Praça da Bandeira, Rebouças, Santa Bárbara, Paulo de Frontin, Centro, Aterro, Botafogo e Urca; metro apenas se o COR publica mudança programada. |
| Água | RSS público Águas do Rio com busca Tijuca e Vila Isabel; somente comunicados recentes e menção explícita de área afetada. A API REST retorna HTTP 500; RSS é alternativa oficial. |
| Energia | Lista pública de manutenção programada da Light, com município, bairro, data e período, sem endereço residencial. Não afirma que todo o bairro ficará sem energia. |
| Ressaca | COR/Marinha quando houver data de validade; INMET quando aplicável. |
| Qualidade do ar | MonitorAr-Rio via ArcGIS, estação Tijuca ou Centro, somente leitura válida do dia, IQAR >=200. |
| Calendário | Feriados nacionais, estaduais e municipais fixos e móveis; pontos facultativos federais explicitamente confirmados para dezembro de 2026 (24 e 31 após 13h); não presume expediente da UNIRIO em 2027. |

**Configuração:** D1 + RESET, conecte ao ponto de acesso do painel e abra http://192.168.4.1/. Marque/desmarque os módulos e escolha “Salvar apenas os avisos”. Credenciais de Wi-Fi preservadas. Todos os módulos começam ligados; a opção de jogo controla também seu ícone.

**Economia e falhas:** nenhuma hora extra de despertar. Na consulta normal de 05h/12h ou RESET, busca módulos habilitados com orçamento adicional de rede de 28 s verificado entre solicitações (uma solicitação iniciada pode ultrapassar esse tempo); nas consultas adaptativas elegíveis, somente COR/INMET com orçamento menor de 10 s. Abaixo de 10% não consulta novos avisos. Cada fonte possui cache e prazo de validade próprios; resposta válida substitui somente os avisos daquela fonte. O painel meteorológico é gravado antes da agenda e dos avisos, que podem redesenhar uma única vez se os pixels mudarem. O Wi-Fi é desligado antes do deep sleep.

**Limitações:** o e-paper não recebe notificações em tempo real. Um alerta pode permanecer visível até o próximo despertar mesmo após expirar. Falta de dados não indica normalidade. A disponibilidade de notícias oficiais e sua redação limita a cobertura; não há scraping de notícias genéricas, segurança pública, coleta de lixo, suspensão interna da UNIRIO, perturbação do metrô em tempo real (API autenticada) ou falta de energia não programada. Os avisos não substituem canais de emergência.

## Hardware e compatibilidade

| Item | Especificação |
| --- | --- |
| Dispositivo-alvo | TRMNL 7,5″ OG DIY / BYOD, placa EE04 |
| Microcontrolador | Seeed Studio XIAO ESP32-S3 Plus |
| Flash | 16 MiB |
| PSRAM | 8 MiB OPI |
| E-paper | GDEY075T7, controlador UC8179, monocromático com waveform 4G |
| Resolução | 800 × 480 |
| Wi-Fi | 2,4 GHz |
| Partição do aplicativo | 3 MiB, app0 em 0x10000 |
| Esquema Arduino | app3M_fat9M_16MB |

**Não grave em versões de três cores, telas diferentes, ESP32 que não sejam ESP32-S3, ou placas com outra pinagem/partição.** O nome “BYOD 7,5″” por si só não garante compatibilidade. Verifique o modelo da placa e da tela.

### Pinagem utilizada

| Sinal | GPIO |
| --- | ---: |
| EPD CS | 44 |
| EPD DC | 10 |
| EPD RESET | 38 |
| EPD BUSY (ativo em nível baixo) | 4 |
| SPI CLK | 7 |
| SPI MOSI | 9 |
| Medição de bateria (ADC) | 1 |
| Habilitação da medição de bateria | 6 |
| Botão D1 (reconfiguração, ativo em nível baixo) | 2 |

A pinagem é a do firmware existente, não uma recomendação genérica de montagem. A versão 1.6.0 usa 2.948.043 bytes de programa (93% dos 3.145.728 bytes disponíveis na partição) e 54.148 bytes de variáveis globais (16% da RAM dinâmica reportada pelo compilador); o arquivo app.bin tem 2.948.304 bytes. A PSRAM auxilia no framebuffer de 96.000 bytes e nas alocações maiores.

## Instalação e configuração

### Atualizar pelo Windows (10/11 x64)

Compatível com o Rio E-Ink 1.3.0, 1.3.1, 1.3.2, 1.4.0, 1.4.1, 1.4.2, 1.4.3, 1.4.4, 1.5.0, 1.5.1 e 1.5.2 já gravados na placa compatível.

1. Baixe o [artefato da compilação 1.6.0](https://github.com/sigin/Rio-EInk/actions/runs/47579619278/artifacts/15958150754). O ZIP externo do GitHub contém `Rio_EInk_1.6.0_4G_Instalador_Windows.zip` e `SHA256_INSTALADOR.txt`. Extraia ambos e depois extraia **todo** o ZIP do instalador para uma pasta.
2. Conecte um cabo USB-C **de dados**.
3. Se necessário, coloque a placa em modo de download: segure **BOOT**, toque **RESET**, solte BOOT. Confirme a porta COM no Gerenciador de Dispositivos do Windows (Portas COM e LPT). A porta em modo de download pode ser diferente da porta durante a execução normal.
4. Execute `Atualizar_RioEink.cmd`, informe a COM e confirme o modelo. Não é necessário instalar Arduino, Python ou executar um arquivo PS1.
5. O instalador confere SHA-256, comunicação e a tabela de partições existente; faz **backup integral de 16 MiB** e exige nova confirmação antes da gravação.
6. Grava somente o aplicativo em **0x10000**, mantendo o bootloader, as partições e o NVS (incluindo a configuração de Wi-Fi).
7. Ao concluir, solte BOOT e pressione apenas RESET, aguarde consulta e refresh. A tela pode levar alguns segundos para redesenhar.

SHA-256 do ZIP do instalador compilado em 05/12/2026:

```text
f25b98590bd22e632241c39e229119252712e704adc384c349e1fc6dfef25a4a
```

Os artefatos do GitHub Actions têm retenção de 30 dias. Se o link expirar, use [Actions](https://github.com/sigin/Rio-EInk/actions/workflows/build.yml) para executar novamente o workflow de compilação; baixe o artefato do novo build e confira o SHA-256 correspondente.

### Primeira instalação ou recuperação

O `RioEink_1.6.0_app.bin` **não pode ser gravado no endereço 0x0** de uma placa de fábrica: é apenas o aplicativo. A instalação inicial requer uma imagem completa apropriada ao hardware, com bootloader e tabela de partições, como a distribuição inicial compatível do Rio E-Ink. Faça e preserve um backup integral da flash original antes de substituí-la; não apague a flash indiscriminadamente.

### Wi-Fi e configuração inicial

- Na primeira inicialização sem rede configurada, o painel apresenta uma rede Wi-Fi temporária e sua senha.
- Conecte o celular a essa rede e visite **http://192.168.4.1/**; informe a rede doméstica de 2,4 GHz.
- A janela de configuração dura três minutos. Após gravar as credenciais, a placa reinicia.
- Para trocar o Wi-Fi, segure **D1** e pressione RESET (não confundir D1 com BOOT).
- Um RESET normal força nova consulta completa quando houver rede e tensão suficiente.
- As credenciais e cache ficam no NVS. Não envie senhas ou backups da flash para o repositório.

## Rio E-Ink Hub — CasaOS

O [Hub 1.0](hub/) é uma aplicação web local opcional (FastAPI, SQLite, HTML/CSS/JS e Docker Compose). O ESP32 continua independente da aplicação, com as mesmas fontes, cache, dados meteorológicos e horários. O Hub não tenta acordar o dispositivo. Em cada despertar elegível, após a associação Wi-Fi, há uma troca curta para receber configurações e comandos; no fim da sessão, após o display e avisos, outra troca reporta o resultado e o próximo despertar. Se o primeiro contato falhar, não há repetição ou segundo contato naquela sessão. Abaixo de 10% ou carga indeterminada não há sincronização. Cada troca tem orçamento de socket de 1,5 segundo, sem resolver DNS; o Wi-Fi pode ficar ligado por mais tempo até o relatório.

- Importe o [Compose para CasaOS](hub/docker-compose.casaos.yml) pela interface gráfica, com imagem `ghcr.io/sigin/rio-eink-hub:1.0.0` pré-compilada via [GitHub Actions](https://github.com/sigin/Rio-EInk/actions/workflows/publish-hub.yml) para AMD64 e ARM64. O pacote GHCR nasce privado; consulte [as opções de acesso e instalação](hub/README.md#instalação-pela-interface-gráfica-do-casaos-imagem-pronta). Sem compilação local.
- Alternativamente, instale o [pacote CasaOS](https://github.com/sigin/Rio-EInk/actions/runs/47579619278/artifacts/15958100352), execute Docker Compose e abra a interface HTTP na porta 8787. A aplicação gera senha administrativa na primeira inicialização; consulte `docker compose exec -T hub cat /data/admin.secret`. Instruções completas em [hub/README.md](hub/README.md).
- O pareamento ocorre no portal físico D1 + RESET, usando IPv4 privado, porta, ID e chave gerados no Hub; não altera credenciais Wi-Fi.
- Configuração desejada: 12 categorias de avisos e habilitação da política adaptativa; 05h/12h fixos. A primeira conexão adota opções locais; mudanças posteriores são versionadas e confirmadas somente após o painel reportar revisão persistida. Alteração local via D1 mantém-se até uma nova revisão. O usuário pode reaplicar versões anteriores.
- Comandos assíncronos de consulta completa, redesenho e diagnóstico: pendente, entregue, confirmado, falho ou cancelado; o dispositivo deduplica comandos reconhecidos. Não executa código nem instala atualizações arbitrárias.
- Reporta bateria estimada/tensão, conexão, memória, versão, duração da sessão até o envio, diagnóstico HTTP/JSON, resultado global da previsão, próxima oportunidade, sete dias de previsão e até 12 avisos em cache. Histórico de relatórios por até 366 dias.
- A configuração é armazenada em NVS separado (`rio-hub`), preservando o layout do cache meteorológico. Sem vínculo ou indisponibilidade do Hub, mantém a previsão e as últimas configurações locais. Sem novas conexões se o Wi-Fi estiver indisponível.
- Comunicação ESP32/Hub autenticada com HMAC-SHA256 e nonce por mensagem, resposta autenticada, proteção contra replay. **HTTP sem criptografia nesta fase: rede local confiável somente. Nunca exponha a porta 8787 à internet.** A chave não é uma senha de Wi-Fi. Container sem root, sem Docker socket, banco e chaves num volume persistente.

A instalação do Hub foi validada pelo CI com Docker Compose, autenticação, sincronização simulada via HTTP e persistência após restart. A comunicação com a placa física e o consumo adicional ainda precisam ser medidos. **Não há OTA, coleta meteorológica independente, ajuste arbitrário de horários/bairros, galeria de artes ou espelhamento da imagem nesta versão.** A telemetria já permite iniciar a coleta histórica das previsões consolidadas.

SHA-256 do ZIP Hub: `05ba1e679f88125517312bdf02239e2fe2bfdc4f215d99c6c033f20efe50fe6e`.

## Como a previsão é calculada

### Região de referência

O firmware foi feito para hábitos na **Tijuca, Vila Isabel, Centro e Urca**, e não simplesmente para o centro geográfico de uma cidade enorme. Consulta quatro pontos de referência públicos; não usa GPS, endereço residencial ou geolocalização do usuário.

| Área | Latitude | Longitude | Papel |
| --- | ---: | ---: | --- |
| Tijuca/Muda | -22,93278 | -43,24333 | Referência principal para a semana e o dia atual. |
| Vila Isabel | -22,91609 | -43,25083 | Segundo ponto prioritário/fallback. |
| Centro | -22,9068 | -43,1729 | Contexto e fallback. |
| Urca | -22,95583 | -43,16667 | Contexto e fallback. |

A ordem de fallback é **Tijuca → Vila Isabel → Centro → Urca**. Com Tijuca disponível, os outros bairros complementam a avaliação de risco e podem indicar chuva nos arredores, mas não substituem arbitrariamente a temperatura ou o volume de chuva local pelo ponto mais chuvoso. A previsão não tem resolução de rua.

### Fontes de dados

| Fonte | Uso |
| --- | --- |
| [Open-Meteo Forecast API](https://open-meteo.com/en/docs) | Previsão base de sete dias: temperatura máxima/mínima, umidade horária, códigos meteorológicos, precipitação e probabilidade horária. |
| ECMWF IFS, NOAA GFS e DWD ICON (via Open-Meteo) | Modelos determinísticos comparados para obter volume de chuva e tipo de condição. |
| GEM canadense (via Open-Meteo) | Complemento para detectar divergência e ampliar a faixa de chuva quando necessário; **não** entra na média principal. |
| [Open-Meteo Ensemble API](https://open-meteo.com/en/docs/ensemble-api) | Probabilidade diária e distribuição do volume de chuva, usando membros ECMWF e GFS. |
| [COR / Sistema Alerta Rio](https://cor.rio/) | Boletins meteorológicos locais como informação qualitativa. |
| [Medições do radar COR / Alerta Rio](https://appcor.cor-rio.work/api/estacoes-chuva/) | Pluviômetros reais da Grande Tijuca; permitem corrigir inconsistências quando a chuva já ocorreu. |
| [INMET](https://portal.inmet.gov.br/) | Previsão municipal qualitativa quando não há boletim COR aplicável. |
| ESPN | Consulta opcional da agenda do Flamengo; não participa da meteorologia. |

Não depende de conta, assinatura, chave paga ou scraping do Climatempo. Usa endpoints públicos e HTTPS com verificação de certificados. As fontes não têm garantia de disponibilidade contínua; disponibilidade, licenças e formatos podem mudar.

### Volume esperado de chuva (mm)

Desde a versão 1.5.2, a estimativa preferencial vem da distribuição conjunta de precipitação diária dos ensembles ECMWF IFS (51 membros) e GFS GEFS (31 membros). Não é feita nova consulta: o firmware reaproveita os membros que já consultava para a probabilidade de chuva.

1. Exige ao menos 90% de valores válidos em cada família. Quando ambas estão disponíveis, cada família tem peso de 50%, independentemente da quantidade de membros. Quando apenas uma atende ao critério, utiliza essa família.
2. Ordena os volumes em décimos de milímetro e calcula os quantis ponderados P10, P50 e P90 da distribuição empírica (primeiro valor cujo peso acumulado atinge o percentil).
3. Usa a mediana P50 como estimativa central. Hoje e amanhã, exibe P10–P90 quando a amplitude é de pelo menos 2 mm ou cruza o limiar de 0,4 mm; nos cinco dias posteriores exibe a mediana. A faixa representa os 80% centrais da distribuição modelada, **não um intervalo de confiança calibrado nem um limite máximo físico**.
4. Sem família de ensemble válida, mantém o fallback determinístico: média IFS/GFS/ICON quando há pelo menos dois disponíveis, senão estimativa base válida; GEM complementa a faixa min–max, não a média. A mesma regra de amplitude e limiar define quando exibir essa faixa.
5. Observações locais preservam o limite inferior de chuva já medida; boletins qualitativos não inventam milímetros. A chuva prevista pode influenciar a condição e a ilustração.

Outras áreas de referência não substituem os milímetros da Tijuca quando ela está disponível. Se dois modelos determinísticos indicarem pelo menos 20 mm em uma área vizinha e a estimativa local for menor, o painel poderá sinalizar o risco regional. Se pelo menos 20% da distribuição ponderada de ensemble apontar 20 mm ou mais, poderá sinalizar essa probabilidade local. São limiares heurísticos de volume **diário**, não de intensidade horária, e não substituem alertas oficiais. Os avisos são independentes por dia e fonte, ficam no cache até expirar ou serem substituídos por dados válidos e não exigem novo despertar ou requisição.

### Probabilidade diária

Computa a fração de membros de cada família de ensembles que preveem ao menos 0,4 mm no dia. Usa até 51 membros ECMWF IFS e 31 GFS GEFS; exige ao menos 90% dos membros válidos de uma família, combina as famílias disponíveis com pesos iguais e arredonda a probabilidade em passos de cinco pontos percentuais. Informações ausentes não são interpretadas como ausência de chuva.

Caso os ensembles estejam indisponíveis, `~75%`, por exemplo, indica o maior valor de probabilidade **horária** fornecido pelo modelo base, e não uma probabilidade diária equivalente. Uma probabilidade numericamente alta não significa chuva durante a mesma porcentagem das horas do dia.

### Correção com medições de chuva do Alerta Rio

Os modelos podem indicar pouca ou nenhuma chuva enquanto está chovendo em um bairro. O painel cruza a previsão com estações reais, exigindo leitura do dia local, coerência entre acumulados e idade máxima de 30 minutos (tolerância de dois minutos para relógios adiantados).

- A estação **Tijuca/Muda** fornece um limite inferior do volume já observado quando Tijuca é a referência. As demais ajudam a sinalizar chuva recente na região, não a alterar o total numérico da Tijuca.
- Utiliza acumulado móvel de quatro horas quando esse intervalo está inteiramente no dia atual; antes disso, utiliza o acumulado de uma hora se estiver dentro do dia. Nunca presume que as últimas 24 horas equivalem ao dia civil.
- Guarda o maior limite comprovado para o mesmo dia e local. Não soma intervalos sobrepostos; portanto, esse limite pode ser menor que o verdadeiro total do dia.
- Se já foi observado pelo menos 0,4 mm, a probabilidade de ter ocorrido chuva no **dia inteiro** é 100%. Isso não indica certeza de chuva nas próximas horas.
- Mesmo quando a atualização de previsão falha, medições válidas podem corrigir o limite de uma previsão em cache referente ao mesmo dia.

Exemplos de apresentação (valores ilustrativos):

| Exibição | Significado |
| --- | --- |
| 75% · 8 mm | Probabilidade diária estimada e volume central. |
| 90% · 6–15 mm | Faixa central modelada (P10–P90), ou divergência determinística no fallback. |
| ~75% · 8 mm | Probabilidade horária máxima em fallback. |
| 100% · 6,2–13,6 mm / Já: 6,2 mm (mín.) | Já choveu pelo menos 6,2 mm; o limite inferior não pode ser menor que o observado. |
| 100% · 6,2+ mm | Já foi medido 6,2 mm ou mais; não há estimativa superior confiável acima da observação. |
| -- mm | Chuva é possível, mas não há volume confiável a exibir. |

A observação não substitui uma previsão de curtíssimo prazo baseada em radar. O projeto não utiliza scraping de sites comerciais e não afirma que seu resultado é sempre melhor que uma previsão humana local.

## Periodicidade adaptativa

A partir da 1.4.4, o ESP32 usa horário civil do Rio (BRT, UTC-3) e determina o próximo despertar conforme risco, mês, disponibilidade de dados e bateria.

| Horário | Quando consulta | Tipo |
| --- | --- | --- |
| **05h00** | Todos os dias, bateria suficiente | Completa (sete dias). |
| **12h00** | Todos os dias, bateria suficiente | Completa, reavalia instabilidade. |
| **15h30** | Outubro a abril; nos demais meses, somente se houver risco ou informação incompleta | Leve se a previsão estiver estável; completa se houver risco. |
| **18h30** | Somente se persistir instabilidade ou dados insuficientes | Completa. |
| **20h30** | Somente se houver sinais de risco forte | Completa. |

As duas consultas principais são mantidas mesmo no período seco, salvo tensão crítica. São normalmente duas a cinco oportunidades por dia; resets manuais, configuração e tentativas de recuperação podem acrescentar despertares. O timer RTC pode ter pequeno desvio; sincroniza o relógio por NTP ao se conectar e evita duplicar um horário caso desperte um pouco antes.

### Critérios de risco (OR, basta um critério)

**Instabilidade / risco moderado**: previsão incompleta ou falha; trovoadas; boletim local indicando chuva; probabilidade horária máxima ≥30%; precipitação prevista restante ≥3 mm; chuva recente ≥0,4 mm na última hora em estação da Grande Tijuca; divergência entre os modelos de precipitação restante ≥3 mm em Tijuca ou Vila Isabel.

**Risco forte (20h30)**: trovoadas; ≥8 mm previstos para o restante do dia; ≥2 mm medidos na última hora; probabilidade horária ≥60% **e** ≥3 mm previstos; ou divergência ≥3 mm nos pontos prioritários **e** previsão máxima restante ≥5 mm. Falha de dados ou boletim genérico, isoladamente, não dispara o horário excepcional.

A avaliação após o meio-dia considera as horas **restantes** até a meia-noite, incluindo a hora corrente (mesmo parcialmente transcorrida) e a precipitação correspondente à hora que termina à meia-noite. Não usa todo o acumulado desde a manhã para justificar novas consultas noturnas. O risco é comparado entre pontos e modelos, não a soma dos volumes de bairros distintos.

### Consultas leves e completas

Uma consulta leve das 15h30 busca os pluviômetros e a previsão horária resumida de dois dias. Se a leitura estiver fresca e não surgir risco novo, reutiliza a semana já calculada. Dados incompletos, nova observação de chuva ou risco promovem a consulta para completa. A completa consulta também os modelos, ensembles e fontes locais dentro dos limites de tempo disponíveis.

### Fluxo geral

```mermaid
flowchart TD
  A[Despertar ou RESET] --> B[Medir bateria e carregar cache]
  B --> C{Tensão suficiente?}
  C -- Não --> H[Manter dados e indicar bateria baixa]
  C -- Sim --> D{Consulta opcional e bateria abaixo de 10%?}
  D -- Sim --> H
  D -- Não --> E[Wi-Fi e sincronização do relógio]
  E --> F{Consulta leve?}
  F -- Sim --> G[Pluviômetros + previsão horária]
  G --> I{Novo risco ou dados incompletos?}
  I -- Sim --> J[Previsão completa e refinamentos]
  I -- Não --> K[Conservar previsão em cache]
  F -- Não --> J
  J --> L[Renderizar e validar conteúdo meteorológico]
  K --> L
  H --> L
  L --> M{Imagem mudou ou RESET manual?}
  M -- Sim --> N[Refresh 4G se tensão permite e salvar estado se válido]
  M -- Não --> O[Sem refresh]
  N --> P[Agenda Flamengo e avisos habilitados se aplicável]
  O --> P
  P --> R[Atualizar tela somente se avisos ou jogo alterarem pixels]
  R --> Q[Desligar rede e programar deep sleep]
```

### Por que esses horários?

Os estudos de precipitação da cidade mostram concentração de chuvas de primavera/verão da tarde à madrugada e distribuição mais uniforme no outono/inverno associada a frentes frias. Além disso, os modelos globais têm ciclos típicos de seis horas e podem levar quatro a seis horas para ficar disponíveis; as medições dos pluviômetros chegam com frequência muito maior. Assim, mais consultas aos modelos nem sempre trazem informações novas, enquanto as consultas ao Alerta Rio ajudam especialmente durante a tarde e noite.

Referências: [Climatologia da precipitação no município do Rio de Janeiro (1997–2006)](https://www.scielo.br/j/rbmet/a/CFKyTRdyn3NHXFG3hQ9DsvR/), [Climatologia de chuvas intensas no município do Rio de Janeiro (1997–2016)](https://www.scielo.br/j/rbmet/a/RsP5CT4MLXwVdXXnkNtSBXL/), [Alerta Rio](https://www.sistema-alerta-rio.com.br/institucional/quem-somos/), [Open-Meteo — rodadas individuais](https://open-meteo.com/en/docs/single-runs-api).

## Análises históricas

### 1. Comparação de modelos de chuva (2026)

Auditoria de 478 pares estação-dia de janeiro a agosto de 2026, usando medições do CEMADEN republicadas e previsões arquivadas com horizonte de 24 horas. Estações Usina e Higienópolis, a cerca de 2,26 km e 5,42 km dos pontos de referência. Os dados têm limitações espaciais e temporais, não constituem validação para cada rua.

| Estratégia | Resultado |
| --- | ---: |
| Média IFS/GFS/ICON | Erro absoluto médio (MAE) de 3,52 mm; 14 falhas de detecção de chuva ≥1 mm. |
| IFS isolado | 17 falhas de detecção de chuva ≥1 mm. |
| GFS isolado | 23 falhas. |
| ICON isolado | 42 falhas. |
| Média incluindo GEM | MAE de 3,66 mm. |
| Faixa de modelos sem GEM | Observação dentro da faixa em 326/478 (68,2%). |
| Faixa com GEM | Observação dentro da faixa em 337/478 (70,5%). |

Conclusão para essa amostra: manter GEM apenas na faixa de divergência e no risco, preservando a média dos três modelos originais no fallback determinístico. O resultado não garante superioridade em outros períodos e não valida os percentis de ensemble introduzidos depois.

**Dados e metodologia:** [comparação CSV](updates/1.4.2/Windows/AUDITORIA_COMPARACAO.csv), [métricas JSON](updates/1.4.2/Windows/AUDITORIA_METRICAS.json), [metodologia](updates/1.4.2/Windows/AUDITORIA_METODOLOGIA.txt), [comparação incluindo GEM](updates/1.4.3/Windows/AUDITORIA_GEM_COMPARACAO.csv), [métricas com GEM](updates/1.4.3/Windows/AUDITORIA_GEM_METRICAS.json). Fonte das medições republicadas: [monitor-chuva-rj](https://github.com/Pimentel-Andre/monitor-chuva-rj).

### 2. Horários de ocorrência de chuva (2020–2022)

Análise complementar feita para a versão 1.4.4. Foram consideradas medições de precipitação de 15 em 15 minutos de cinco estações do Alerta Rio, com **5.211 pares estação-dia completos** (3.050 na estação chuvosa de outubro a abril, 2.161 nos demais meses). Foram excluídos dias com falhas ou registros inválidos; não se imputou chuva zero em lacunas. Horários tratados como civis locais.

| Período do dia | Tijuca/Muda: parcela do volume de chuva de outubro a abril |
| --- | ---: |
| 00h–06h | 21,2% |
| 06h–12h | 11,7% |
| 12h–18h | 25,1% |
| 18h–00h | 42,0% |

Na Tijuca/Muda, dos 609 dias completos na estação chuvosa, 208 tiveram ao menos 1 mm de chuva; 140 tiveram pelo menos 1 mm **depois de 16h**. Ou seja, 67,1% do volume de chuva aconteceu depois do meio-dia. A concentração noturna também foi identificada nos outros locais:

| Estação | Volume de chuva após 18h na época chuvosa |
| --- | ---: |
| Tijuca/Muda | 42,0% |
| Tijuca/Sumaré | 40,3% |
| Grajaú | 41,9% |
| Saúde/Centro | 44,5% |
| Urca | 42,6% |

Em uma simulação na Tijuca/Muda para intervalos com pelo menos 0,4 mm/15 min, comparando os horários antigos (05h/12h/16h) com os cinco novos **sempre ativos**, o tempo médio até a próxima oportunidade programada de consulta caiu de 338 para 190,2 minutos (~43,7%). A proporção de intervalos com espera superior a três horas caiu de 70,3% para 43,5%.

**Interpretação correta:** a simulação mede oportunidades temporais para consultar dados, não a latência real de detecção de cada evento, nem a precisão de previsões. Como na prática só alguns horários são adaptativos e os pluviômetros exibem acumulados móveis, o benefício real pode ser menor. A comparação de previsões de rodadas intradiárias com medições no mesmo dia ainda é uma etapa de calibração futura.

- [Base republicada por etrotta — Alerta Rio/Data.Rio](https://huggingface.co/datasets/etrotta/weather-alertario).
- [Script reprodutível da análise](https://github.com/sigin/Rio-EInk/blob/af1563272e2aa24bbed4ea5191422fb915d5c86f/audit/hourly_climatology.py).
- [Execução e relatório JSON (artefato)](https://github.com/sigin/Rio-EInk/actions/runs/47564894147).

### 3. Distribuição de ensemble (1.5.2)

A consulta aos membros individuais de 05/12/2026 permitiu testar o cálculo de percentis e o peso igual por família. No teste real da compilação, a previsão de 06/12 para a Tijuca retornou P10=2,8 mm, mediana=10,4 mm, P90=22 mm, chance diária modelada de chuva de 100% (após arredondamento) e 13% dos cenários ponderados com 20 mm ou mais. Esses valores são uma fotografia da rodada, não uma previsão permanente nem verificação por observações. Não foi possível produzir uma comparação histórica confiável desses percentis: a [documentação do Ensemble API](https://open-meteo.com/en/docs/ensemble-api) indica disponibilidade dos membros individuais por três dias, e consultas a datas mais antigas em novembro retornaram valores ausentes no teste; a consulta de rodada individual de 15/11 para esse ensemble também não estava disponível. Não se confundem médias ou spreads históricos com os membros individuais.

A melhoria representa melhor a dispersão dos cenários recém-disponíveis, mas ainda não há comprovação de ganho de precisão ou cobertura de 80% na chuva observada. Uma auditoria futura deve guardar os dados por rodada, verificar contra pluviômetros locais e avaliar erro da mediana, cobertura P10–P90 e calibração dos limiares de risco.

## Maracanã e Flamengo

A finalidade é avisar discretamente sobre a possibilidade de impacto no trânsito. Quando existe um compromisso confirmado do **Flamengo no Maracanã no dia civil atual**, o painel mostra somente o ícone circular do estádio no cabeçalho.

A consulta usa o calendário público da ESPN para o time 819, filtra as competições, valida o estádio (nome/identificador), cidade, participação do Flamengo, temporada, status e data convertida de UTC para BRT. Partidas canceladas, suspensas, adiadas ou em outros estádios (incluindo Maracanãzinho) não devem gerar o ícone. Horários incertos não são inventados.

O módulo de futebol é **independente**:

- A previsão meteorológica é renderizada e validada **antes** da consulta esportiva.
- Consulta o calendário nas atualizações completas principais e em RESET normal, se estiverem satisfeitas as condições de rede, previsão, display e bateria. Às 15h30, pode tentar novamente numa consulta completa se a situação do jogo estiver desconhecida ou desatualizada. Não consulta às 18h30/20h30.
- Sem dados confiáveis, mantém eventual confirmação anterior do mesmo dia como desatualizada ou um estado desconhecido; não deduz que há jogo. Na virada do dia a informação anterior expira.
- Falha de agenda ou parsing não invalida a previsão. Se apenas o ícone mudar, pode ocorrer um segundo refresh.
- Pode ser desabilitado no portal de configurações, junto às demais categorias, ou no código com `ENABLE_GAME=false`.

O ícone não significa trânsito confirmado, não representa jogos de outros clubes e não substitui informações de trânsito ou eventos do COR.

## Bateria, cache e tolerância a falhas

- **Deep sleep** entre consultas, Wi-Fi desligado ao terminar, display em hibernação. O E-Ink conserva a imagem sem precisar manter a placa acordada. Não há polling contínuo.
- Calcula um hash dos pixels efetivamente renderizados; evita regravar a tela quando a imagem não muda. RESET manual força tentativa de refresh.
- Abaixo de **10%** de carga medida aparece um ícone de bateria e são suspensas as consultas opcionais e esportivas. As duas principais permanecem quando a tensão é suficiente.
- Abaixo de **3,25 V**, com leitura válida, a rede é suspensa; abaixo de **3,10 V** também se evita o refresh físico. Caso não seja possível atualizar a tela, o aviso só aparecerá quando houver energia suficiente.
- A porcentagem é uma estimativa por curva de tensão, com fator de calibração do ADC, não um medidor preciso de capacidade. Com bateria não identificada, os extras são permitidos por padrão.
- O cache e as credenciais de rede são mantidos em NVS. Migra caches compatíveis de versões anteriores; conserva os dados utilizáveis e indica “Dados anteriores” quando a atualização falha. Dados de dias já passados não devem ser apresentados como hoje.
- Verificação de data e relógio por NTP antes de HTTPS, validação JSON, limites de tamanho/tempo de resposta, fallback para consulta menor da Tijuca e certificados TLS.
- Sem cache utilizável, há tentativas de recuperação com espera progressiva de 5, 15, 30 e até 60 minutos (limitadas também pelo próximo horário regular); abaixo de 10% ou em tensão crítica, essas tentativas extras são evitadas.
- Quando a rede ou dados opcionais falham, o firmware preserva o resultado meteorológico válido sempre que possível. A ausência de dado não equivale a 0 mm de chuva.

Não existe ainda uma medição controlada de consumo por consulta ou autonomia da versão 1.5.0. A autonomia efetiva depende da bateria, Wi-Fi, tempo de TLS, número de atualizações e waveform da tela.

## Diagnóstico e manutenção

### Porta serial no Windows

1. Use cabo de dados e verifique o Gerenciador de Dispositivos.
2. Para gravar firmware, utilize BOOT + RESET e a COM de download.
3. Para ler logs, solte BOOT, pressione RESET normal, identifique a COM que aparece durante a execução do firmware e abra `Diagnostico_Serial.cmd` ou um monitor serial a **115200 baud**.
4. O ESP32 entra em deep sleep, por isso a interface serial pode desaparecer rapidamente. Se necessário, deixe o monitor preparado e pressione RESET novamente. Não mantenha BOOT pressionado para fazer uma consulta normal.

### Logs relevantes

| Prefixo / mensagem | Interpretação |
| --- | --- |
| Battery … V, ~…% | Tensão, percentual aproximado. |
| [WIFI] OK | Conexão e IP obtidos; não confirma ainda que o serviço de previsão está acessível. |
| [NTP] Valid clock | Horário local válido; necessário para datas e HTTPS. |
| [WEATHER/4] / [WEATHER/1] | Consulta de quatro áreas ou fallback Tijuca. |
| [MODELS] / [ENSEMBLE] | Modelos determinísticos e probabilidade. |
| [COR/GAUGES] | Medições válidas e mínimo observado. |
| [ADAPTIVE] | Slot, risco restante, precipitação recente e promoção para consulta completa. |
| [MATCH] | Agenda opcional; erros aqui não significam falha do clima. |
| [ALERTS] | Consultas opcionais, registros de avisos e validade; não invalidam a previsão. |
| [RESULT] | Resultado meteorológico, cache e diagnóstico. |
| No visual change | Consulta ocorreu, mas os pixels não mudaram; e-paper não redesenhado. |
| [SLEEP] | Tempo até o próximo despertar, tipo de consulta e contador de falhas. |

Se aparecer “Previsão indisponível”, leia o diagnóstico e o último resultado serial. Uma conexão Wi-Fi bem-sucedida pode coexistir com falha de DNS, NTP, TLS, HTTP ou JSON. Verifique rede de 2,4 GHz, data/hora, DNS, alimentação e se os endpoints estão disponíveis. RESET tenta agora, salvo restrição de bateria; D1 + RESET abre a configuração de rede.

O projeto usa arquivos CMD, e não exige liberar a política de execução do PowerShell do Windows. Não altere políticas de segurança de toda a máquina para executar um instalador.

### Restaurar um backup

O atualizador gera backup integral de 16 MiB em `backups/` e seu SHA-256. **Guarde em local privado:** o backup pode conter credenciais. Se for necessária recuperação, em modo BOOT, com alimentação estável e usando exclusivamente a imagem original daquela mesma placa, confira o checksum e ajuste a COM e o caminho:

```cmd
ferramenta\esptool.exe --chip esp32s3 --port COM6 --before no-reset --after no-reset --baud 460800 write-flash 0x0 backups\RioEink_antes_1.6.0_XXXXX_XXXXX.bin
```

Essa restauração completa **substitui toda a flash**, inclusive as configurações atuais; só deve ser feita intencionalmente para recuperação. Nunca grave o backup de outra placa.

## Código-fonte e compilação

O repositório conserva a base compactada em partes numeradas e as atualizações sobrepostas por versão.

| Caminho | Conteúdo |
| --- | --- |
| `source/1.3.2/part-*` | Base monocromática histórica. |
| `source/1.4.0/part-*` | Base 4G, artes, fontes, renderizador, firmware, scripts Windows e testes. |
| `updates/1.4.1/`–`updates/1.6.0/` | Arquivos substituídos/adicionados cumulativamente. |
| [RioEink.ino](updates/1.6.0/RioEink/RioEink.ino) | Firmware principal, rede, cache, display e deep sleep. |
| [Alerts.h](updates/1.5.2/RioEink/Alerts.h) | Cache independente, filtros, validade, prioridade, calendário e desenho de avisos. |
| [Provision.h](updates/1.6.0/RioEink/Provision.h) | Configuração local dos módulos, portal de pareamento. |
| [Hub.h](updates/1.6.0/RioEink/Hub.h) | Cliente LAN não bloqueante, assinatura e telemetria. |
| [HubProtocol.h](updates/1.6.0/RioEink/HubProtocol.h) | Validação de revisões, IP privado, opções e comandos. |
| [Hub](hub/) | Servidor web, API, SQLite, Docker e testes. |
| [Adaptive.h](updates/1.4.4/RioEink/Adaptive.h) | Política de horários e risco. |
| [Forecast.h](updates/1.4.4/RioEink/Forecast.h) | Parsing das previsões, datas e calendário de jogos. |
| [LocalWeather.h](updates/1.5.2/RioEink/LocalWeather.h) | Modelos, ensembles, pluviômetros e boletins. |
| [Panel.h](updates/1.4.3/RioEink/Panel.h) | Layout, texto, imagens e interpretação dos valores exibidos. |
| [Config.h](updates/1.4.1/RioEink/Config.h) | Configuração, pontos de referência, calibração e opções. |
| [Windows/LEIA-ME.txt](updates/1.6.0/Windows/LEIA-ME.txt) | Instruções do pacote. |
| [Workflow](.github/workflows/build.yml) | Compilação e empacotamento automatizados. |

### Reconstrução

Execute em Linux, a partir de um clone do repositório. O workflow oficial faz a mesma reconstrução:

```bash
cat source/1.4.0/part-* > source.zip
sha256sum -c source140.sha256
unzip -q source.zip -d work
for version in 1.4.1 1.4.2 1.4.3 1.4.4 1.5.0 1.5.1 1.5.2 1.6.0; do
  cp -a "updates/$version/." work/
done
```

A fonte completa da versão atual fica em `work/RioEink/`. Ao modificar a configuração, preserve os parâmetros de hardware e não versionize senhas. Para mudar os limiares da **1.4.4**, ajuste `Adaptive.h`; as constantes de risco da versão anterior em `Config.h` não governam a nova política. Há opções para desabilitar a lógica adaptativa ou o futebol, habilitar demonstração estática e rodar a imagem em 180°.

### Dependências fixadas

| Componente | Versão |
| --- | --- |
| Arduino CLI | 1.3.1 |
| Arduino ESP32 core | 3.3.5 |
| Adafruit BusIO | 1.17.4 |
| Adafruit GFX Library | 2.0.0 |
| ArduinoJson | 7.4.2 |
| GxEPD2_4G | 1.0.9, commit de006169dba1d905f618d70423f0e1a9215b20c7 |
| esptool | 5.1.0 |

Com as dependências instaladas conforme o workflow:

```bash
bash work/tests/run_tests.sh "$HOME/Arduino/libraries/ArduinoJson/src"

arduino-cli compile \
  --fqbn "esp32:esp32:XIAO_ESP32S3_Plus:PSRAM=opi,PartitionScheme=app3M_fat9M_16MB" \
  --output-dir "$PWD/build" --jobs 4 "$PWD/work/RioEink"
```

O [workflow de build](.github/workflows/build.yml) verifica as fontes por SHA-256, consulta endpoints públicos, executa testes nativos C++, compila a imagem ESP32-S3, compara a partição exata, verifica o tamanho máximo, usa esptool para conferir o binário, incorpora o esptool standalone para Windows, insere o hash do aplicativo no CMD e testa a integridade do ZIP. A compilação validada da 1.6.0 foi feita pelo GitHub Actions no commit [575b5cc](https://github.com/sigin/Rio-EInk/commit/575b5ccecc39a9c0575fe61af2a2c41ad3a0e470).

### Testes

Na 1.4.4 passaram os testes de parsing de previsões, agenda e datas (incluindo virada de dia), fallback, riscos e horários nos 12 meses, limiares de bateria, observações frescas/antigas, divergência entre modelos, detecção de chuva, renderização nativa das quatro tonalidades, fontes acentuadas, 108 cenas e rotação diária. A execução consultou também os endpoints de previsão completa e curta, modelos, ensemble, COR, INMET, pluviômetros e agenda com dados reais disponíveis no momento.

Na 1.5.0, os testes de parsing, prioridade (incluindo hoje versus amanhã), validade, habilitação e isolamento de pixels passaram. Em 05/12/2026, seis consultas públicas (COR, INMET, Light, MonitorAr-Rio e duas buscas RSS de Águas do Rio) responderam por HTTPS com as autoridades certificadoras incorporadas ao firmware. O parser reconheceu boletins reais do COR e INMET; o MonitorAr-Rio retornou zero registros do dia, o que não equivale a qualidade do ar normal. Estes testes não demonstram funcionamento físico no ESP32 nem cobertura completa dos alertas.

Na 1.5.1, os testes de alinhamento por pixels nas oito combinações de jogo, bateria baixa e previsão desatualizada passaram, preservando os demais elementos da tela.

Na 1.5.2, passaram os testes de percentis ponderados, família ausente ou incompleta, fallback, risco por bairro, persistência e validade independente dos avisos, alinhamento dos ícones por pixels nas oito combinações dos indicadores do cabeçalho e parsing dos endpoints meteorológicos reais. Inclui as duas variantes de prévia do cabeçalho.

Na 1.6.0 foram adicionados testes de validação de IPv4/revisões/comandos (C++), autenticação HMAC, replay, pareamento, controle de revisões e estado dos comandos (Python), e build real do Docker com teste HTTP e reinício persistente. Não foram executados testes físicos no ESP32.

O instalador inclui `VALIDACAO_TESTES.txt`, `FONTES_TESTE.txt`, `AVISOS_FONTES_TESTE.txt`, `PREVIA_AVISOS.png` e `PREVIA_AVISOS_COM_ICONES.png` (prévia de sete dias com dados ilustrativos), `firmware/Compilacao.txt`, `firmware/Informacoes_binario.txt` e `SHA256SUMS.txt`. O histórico técnico da primeira versão 4G está em [BUILD.md](BUILD.md).

## Histórico das versões

| Versão | Evolução |
| --- | --- |
| 1.3.x | Painel monocromático, 108 ilustrações e atualização sem assinatura; base histórica. |
| 1.4.0 | Quatro níveis de cinza, fontes e ícones suavizados, assets 2bpp, atualização completa do e-paper. |
| 1.4.1 | Prioridade para Tijuca/Vila Isabel, contexto Centro/Urca, fontes locais. |
| 1.4.2 | Comparação histórica de modelos, melhora da estimativa de chuva, fontes e diagnóstico. |
| 1.4.3 | GEM na faixa de divergência, pluviômetros oficiais e limite inferior observado; agenda isolada da previsão. |
| 1.4.4 | Despertares às 05h/12h/15h30/18h30/20h30, risco das horas restantes, consulta leve, extras suspensos abaixo de 10% e validação climatológica local. | 
| 1.5.0 | Avisos locais configuráveis, sem alterar o layout ou a política adaptativa. |
| 1.5.1 | Avisos alinhados à direita com margem dinâmica; somente ajuste visual. |
| 1.5.2 | Ícones de avisos em coluna vertical; mediana e faixa P10–P90 de até 82 membros de ensemble; contexto de chuva forte para hoje e amanhã, sem consultas adicionais. |
| **1.6.0** | Hub local opcional para CasaOS, configuração assíncrona e telemetria; nenhuma alteração no cálculo meteorológico ou arte. |

## Limitações e créditos

- Modelo meteorológico tem resolução espacial finita. Chuvas convectivas e relevo do Rio podem produzir condições diferentes mesmo entre bairros vizinhos. Volume e probabilidade indicam estimativas, não certezas.
- A mistura de modelos e os limiares de consulta são heurísticas auditadas de forma limitada; faltam um backtest intradiário com rodadas individuais e observações coincidentes e calibração de autonomia na placa física.
- Provedores externos podem descontinuar endpoints. Dados qualitativos, observados e previstos não são equivalentes.
- Para eventos de chuva forte, alagamentos ou risco real, consulte os avisos do [Alerta Rio](https://www.sistema-alerta-rio.com.br/) e COR. O painel não é sistema de alerta de emergência.
- Firmware: GPL-3.0; fontes Open Sans: Apache-2.0; esptool: GPL-2.0. Consulte os arquivos de licença do pacote. Bibliotecas e dados mantêm suas respectivas licenças; menções às marcas apenas identificam compatibilidade ou provedores.
- Dados meteorológicos de [Open-Meteo](https://open-meteo.com/) (ECMWF, NOAA, DWD, ECCC e outros), [COR](https://cor.rio/), [Alerta Rio](https://www.sistema-alerta-rio.com.br/), [INMET](https://portal.inmet.gov.br/) e CEMADEN; agenda esportiva de ESPN. O firmware agrega e transforma esses dados para uso pessoal.

