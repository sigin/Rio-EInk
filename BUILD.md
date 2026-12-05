# Rio E-Ink 1.3.2 | nitidez em e-paper

Atualização para o painel TRMNL OG DIY 7.5 monocromático, XIAO ESP32-S3 Plus, partição app0 3 MiB.

- O firmware e os testes estão em `source/1.3.2/part-*` (concatene para `source.zip`; verifique `source132.sha256`; extraia).
- Renderização nativa de fonte Open Sans com hinting monocromático a cada tamanho; ícones SVG rasterizados a 4x e reduzidos uma única vez; contornos de 108 cenas refinados offline.
- Os artefatos `artwork/refine_eink.py` e `artwork/process_sheets.py` documentam o tratamento. Para reproduzir as imagens a partir do material original, use as pastas `artwork/folhas` e `artwork/colecoes` do pacote original `Rio_EInk_TRMNL_7.5_v1.3.0_108_cenas.zip` guardado pelo proprietário. A primeira etapa depende dos PNGs originais, não dos já tratados.
- Layout, horários e consumo do framebuffer (48.000 bytes) preservados. Inclui correções 1.3.1; 1.3.0 e 1.3.1 podem ser atualizadas diretamente. A compilação não constitui teste físico.
- GitHub Actions reconstrói, testa, compila com SDK fixado e valida partições antes de disponibilizar o instalador Windows.
