# Rio E-Ink Hub 1.0.0 · CasaOS / Docker

Central local para o firmware Rio E-Ink 1.6.0, sem assinatura ou dependência de servidor externo. O ESP32 continua consultando a meteorologia diretamente; o Hub **não** é necessário para o painel funcionar.

## Instalação

Requer um CasaOS ou Linux com Docker Engine e Compose v2 (AMD64 ou ARM64), espaço para uma imagem Python e volume de dados. Não exige PostgreSQL, Redis ou MQTT. A interface utiliza a porta TCP **8787**; precisa estar acessível pela rede Wi-Fi do painel. Reserve o IPv4 do servidor no DHCP do roteador.

1. Copie `Rio_EInk_Hub_1.0_CasaOS.zip` para o servidor, por exemplo via Files do CasaOS.
2. Extraia completamente o ZIP numa pasta de aplicação. Exemplo no terminal/SSH (ajuste o caminho ao arquivo):

```bash
mkdir -p /DATA/AppData/rio-eink-hub
unzip /caminho/Rio_EInk_Hub_1.0_CasaOS.zip -d /DATA/AppData/rio-eink-hub
cd /DATA/AppData/rio-eink-hub
sudo docker compose up -d --build
sudo docker compose ps
sudo docker compose exec -T hub cat /data/admin.secret
```

Se seu usuário já tiver permissão de Docker, retire `sudo`. O build inicial necessita internet para baixar a imagem Python e dependências; depois o gerenciamento funciona na rede local. A imagem é construída no próprio servidor para sua arquitetura. O Compose contém metadados `x-casaos`; a via documentada é o terminal, sem supor que todas as versões do instalador gráfico do CasaOS aceitem `build:`.

3. Acesse `http://IP_DO_CASAOS:8787/` no navegador, usuário **admin**, senha apresentada pelo último comando. Use `hostname -I` no servidor para descobrir o IPv4 da LAN. Não use o IP interno do container.
4. Configure um atalho no painel de aplicativos do CasaOS para esse URL se o ícone não aparecer automaticamente.
5. Para alterar portas, personalize o mapeamento em Compose, por exemplo `8788:8787`, e use 8788 no ESP32.

## Parear o painel

- Instale pelo Windows o firmware **1.6.0** compatível com sua placa, extraindo todo o ZIP. O atualizador preserva NVS/Wi-Fi e faz backup.
- Na interface Hub, clique em **Parear painel**, escolha um nome. Copie o identificador e a chave de 64 caracteres (mostrada uma única vez).
- No dispositivo, segure **D1**, toque **RESET**, solte D1. Conecte-se ao Wi-Fi temporário indicado na tela e abra `http://192.168.4.1/`.
- Na seção Hub, preencha o IPv4 privado do CasaOS, porta (8787 por padrão), ID e chave. Não altere SSID ou senha de Wi-Fi.
- Salve. O painel reinicia e tenta se conectar. Aguarde o primeiro relatório. Se não houver contato, confira IPv4/porta, chave, firewall de LAN, alcance Wi-Fi; o painel continua autônomo. O primeiro contato adota as categorias de avisos existentes, em vez de sobrescrevê-las.
- Para refazer o vínculo, revogue a chave antiga no Hub, crie um novo painel e repita o processo físico. A opção **Desvincular Hub** no portal local conserva as opções atuais e remove a credencial.

## Uso

- **Configuração desejada:** categorias de avisos (12), consultas adaptativas adicionais. 05h e 12h permanecem fixos; locais, níveis de risco e arte não são configuráveis nesta versão.
- **Revisões:** a mudança cria a próxima revisão e só é confirmada quando o ESP32 a informa. A placa guarda configurações em NVS (validada e gravada antes de aplicar). Não regrava em todos os despertares. Alteração local de avisos via D1 permanece até que haja uma revisão maior; o Hub indica divergência e permite reaplicar. Carregar revisão anterior cria uma nova revisão ao salvar.
- **Comandos:** consulta completa (promove uma consulta leve), redesenho, diagnóstico (relatório estruturado). Só um pendente por painel, nunca desperta a placa. Pode cancelar antes da entrega. Se o reporte se perder, a próxima comunicação confirma o ID persistido, mas o resultado fica desconhecido. Consultas não concluídas e redesenhos falhos ficam como falha, não como sucesso.
- **Telemetria:** tensão, carga estimada, RSSI, memória, firmware, última conexão, última previsão, próxima oportunidade, tempo acordado até relatório, diagnóstico global, resultado HTTP/JSON por consulta, previsão final de 7 dias, cache de avisos (até 12; não necessariamente todos exibidos). Histórico de até 366 dias, últimos 120 relatórios no painel. Números inválidos preservam o sentinela do firmware, exibido como desconhecido.
- **Offline:** o equipamento dorme; último contato atrasado não significa que esteja desligado. Se a bateria for desconhecida/abaixo de 10%, a integração é suspensa. Com falha de Wi-Fi, obviamente não há como enviar relatório; NTP inválido ainda pode ser reportado se houver Wi-Fi.
- A placa não mantém WebSocket ou MQTT, não abre serviço de rede permanente. Faz duas mensagens autenticadas por sessão elegível: check antes da meteorologia (adota nova revisão e busca comando), report no fim (somente se check aceito). Cada troca tem orçamento de socket de 1500 ms, sem DNS nem nova tentativa. Não cria novos despertares; pode manter Wi-Fi ligado um pouco mais até o relatório. O consumo real precisa ser medido na placa.

## Segurança e persistência

**Apenas LAN confiável. Não abra a porta 8787 na internet e não use port forwarding.** O ESP32 só aceita IPv4 privado (RFC1918) e porta configurada fisicamente; usa HMAC-SHA256 por mensagem, nonce aleatório de 128 bits e assinatura da resposta vinculada ao nonce, rejeição de replay no banco. HMAC garante autenticação/integridade, **não criptografia**. Nesta versão, HTTP na LAN (inclusive Basic Auth da administração) não protege contra captura de tráfego; use rede privada confiável e senha exclusiva, ou proxy HTTPS para administração (a rota da placa fica HTTP local). A chave é cadastrada no portal físico com Wi-Fi AP protegido; o Hub não recebe credenciais da rede Wi-Fi da casa. Não há execução arbitrária, configuração remota de Wi-Fi ou OTA.

O container roda sem root, sem privilégios extras e sem acesso ao Docker socket. Banco SQLite, senha e credenciais ficam no volume nomeado com acesso restrito. Não compartilhe o volume nem seus backups: contêm chaves. Reiniciar o container preserva o banco. Não use `docker compose down -v` (remove o volume). Para backup consistente, pare o serviço e copie o volume conforme as rotinas de backup do Docker; reinicie depois. Para exportar uma cópia local sem apagar dados:

```bash
sudo docker compose stop hub
mkdir -p ./backup
sudo docker compose cp hub:/data/. ./backup/
sudo chmod -R go-rwx ./backup
sudo docker compose start hub
```

Guarde a cópia em local privado; se o comando de cópia falhar, reinicie o Hub imediatamente. Rotação manual da senha administrativa: com o container em execução, use `docker compose exec hub sh` e grave uma nova senha longa em `/data/admin.secret` de forma privada (não cole em logs ou comandos do shell com histórico). Reabra o navegador para autenticar.

## Desenvolvimento

```bash
python -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt httpx
python -m unittest discover -s tests -v
RIO_DATA=./dev-data uvicorn app:app --port 8787
```

O CI compila o firmware separado e testa o Hub. A integração elétrica e de rede real, bateria e instalação no CasaOS do usuário precisam de teste físico. Nesta primeira entrega não há OTA, renderização de imagem remota, ajuste arbitrário de horários/bairros, coleta independente de modelos nem processamento meteorológico no servidor. O histórico de previsões finais já começa a ser coletado para a próxima etapa.
