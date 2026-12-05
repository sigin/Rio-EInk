# Rio E-Ink 1.3.1

Repositório privado de compilação reproduzível para o TRMNL OG DIY / XIAO ESP32-S3 Plus / EE04. Os blocos binários em `source/` compõem o ZIP do código-fonte e dos modelos de instalação; `cat source/part-* > source.zip && sha256sum -c source.sha256` reconstrói e autentica o pacote. O pipeline valida a previsão e o layout, compila com SDK 3.3.5, confere a tabela de partições e gera o atualizador Windows com esptool oficial 5.1.0. Nenhuma credencial Wi-Fi está no código.
