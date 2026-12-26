<div align="center">

# WinterTranslate

**Legendas em tempo real para o áudio do Windows**

Transcreva no idioma original ou traduza para inglês. A legenda acompanha o vídeo, inclusive em outro monitor.

[**Baixar para Windows x64**](https://github.com/AlexWintersky/WInterTranslate/releases/latest/download/WinterTranslate-Setup-x64.exe) · [Todas as versões](https://github.com/AlexWintersky/WInterTranslate/releases) · [Escolher modelo](#qual-modelo-escolher) · [Instalar offline](#instalação-offline)

![Painel de captura com prévia das legendas](assets/painel.png)

</div>

## Novidades da [versão 1.1.1](CHANGELOG.md)

Com GPU dedicada, o app prepara o modelo ao abrir. A captura das legendas só começa ao clicar em **Iniciar legendas**. Pausar, trocar o idioma ou o dispositivo e ajustar o filtro ou o ritmo mantém os modelos na memória. Ao mudar de modelo Whisper, o app substitui apenas o modelo de reconhecimento.

A edição CUDA carrega o Gemma 4 quando selecionado e o mantém disponível mesmo se você voltar à tradução direta. Para liberar a memória de vídeo, escolha **Sair** na bandeja do Windows. Sem GPU dedicada, a edição pública aguarda sua confirmação antes de usar a CPU.

## Versão 1.1.0

O WinterTranslate procura pausas próximas ao limite de cada bloco para evitar cortar palavras. O idioma de entrada selecionado aparece na janela durante a captura.

O **instalador para Windows** usa Whisper. A [edição CUDA para desenvolvedores](BUILD.md#edição-local-cuda) também oferece tradução para inglês com Gemma 4.

## Primeiros passos

1. Abra **WinterTranslate-Setup-x64.exe** e selecione **Small** para começar. O instalador baixa somente o modelo escolhido, verifica seu SHA-256 e prepara os arquivos para Windows ML. O processamento de áudio funciona offline.
2. Em **Áudio**, escolha **Som do computador** e o dispositivo usado pelo navegador. Se tiver dúvida, reproduza um vídeo e clique em **Detectar som do PC**. A busca mede as saídas durante quatro segundos e pode iniciar as legendas automaticamente.
3. Em **Idioma falado**, escolha o idioma da série ou mantenha **Automático**. Em **Legendas**, escolha **Original** para transcrever ou **English** para traduzir. Para uma série turca, experimente **Türkçe → English**.
4. Clique em **Iniciar legendas** e aguarde **Ouvindo**. **Alt + N** inicia ou pausa a sessão. O atalho pode ser alterado na aba **Áudio**.

Fechar a janela recolhe o painel para a bandeja. Para sair por completo, clique com o botão direito no ícone e escolha **Sair**.

## Qual modelo escolher?

Os tamanhos de download são aproximados. Os links da tabela apontam para os pesos multilíngues oficiais do [OpenAI Whisper](https://github.com/openai/whisper). A instalação converte esses pesos para o formato de execução do Windows e ocupa mais espaço que o download.

| Modelo | Download | Quando escolher |
|---|---:|---|
| [Tiny](https://openaipublic.azureedge.net/main/whisper/models/65147644a518d12f04e32d6f3b26facc3f8dd46e5390956a9424a650c0ce22b9/tiny.pt) | 76 MB | Menor consumo e testes em CPU |
| [Base](https://openaipublic.azureedge.net/main/whisper/models/ed3a0b6b1c0edf879ad9b11b1af5a0e6ab5db9205f891f668f8b0e6c6326e34e/base.pt) | 145 MB | Máquinas com poucos recursos |
| [Small](https://openaipublic.azureedge.net/main/whisper/models/9ecf779972d90ba49c06d968637d720dd632c55bbf19d441fb42bf17a411e794/small.pt) | 484 MB | Equilíbrio entre precisão e velocidade |
| [Medium](https://openaipublic.azureedge.net/main/whisper/models/345ae4da62f9b3d59415adc60127b97c714f32e89e936602e85993674d08dcb1/medium.pt) | 1,53 GB | Uma opção intermediária para diálogos difíceis |
| [Turbo](https://openaipublic.azureedge.net/main/whisper/models/aff26ae408abcba5fbf8813c21e62b0941638c5f6eebfb145be0c9839262a19a/large-v3-turbo.pt) | 1,62 GB | Transcrição no idioma original. Não oferece tradução |
| [Large v3](https://openaipublic.azureedge.net/main/whisper/models/e5b1a55b89c1367dacf97e3e19bfd829a01529dbfdeefa8caeb59b3f1b81dadb/large-v3.pt) | 3,09 GB | Prioridade à precisão, com mais memória e tempo de processamento |

Para adicionar outro modelo, encerre o app pela bandeja e execute o instalador novamente. Os modelos anteriores permanecem disponíveis em **Áudio → Reconhecimento**. Reserve cerca de 2 GB livres para instalar Small e 11 GB para Large v3. A conversão pode demorar vários minutos. Depois da instalação, Small ocupa aproximadamente 1,13 GB e Large v3 cerca de 6,44 GB.

### Instalação offline

Copie o instalador e o arquivo **.pt** desejado para a mesma pasta, mantendo o nome exato do link. Para Turbo, use **large-v3-turbo.pt**. Selecione a opção marcada como **offline**. O instalador confere o SHA-256 do arquivo antes de convertê-lo. Para adicionar mais modelos, repita a instalação.

O app é instalado em `%LOCALAPPDATA%\Programs\WinterTranslate`, com um atalho no menu Iniciar e um atalho opcional na área de trabalho. Para remover o app, encerre-o pela bandeja e apague a pasta de instalação e os atalhos. Guarde `WinterTranslate.ini` se quiser manter os ajustes.

## Hardware e privacidade

- Windows 10 x64 atualizado ou Windows 11 x64, com Windows ML e drivers atualizados. A edição pública dispensa Python, CUDA e uma instalação separada do PyTorch.
- **GPU dedicada primeiro.** O aplicativo procura uma placa dedicada compatível com DirectML e prioriza a de maior memória dedicada. A seleção admite NVIDIA, AMD e Intel. O modelo da placa exibido nas imagens é apenas o da máquina de teste.
- **Sem GPU dedicada**, inclusive em máquinas apenas com vídeo integrado, o aplicativo pede confirmação antes de usar a CPU. Isso pode aumentar o atraso e causar perda de trechos. Comece por Tiny ou Base. Cancelar mantém o app pausado.
- **Se a GPU falhar**, o aplicativo informa o erro. Confira o driver, feche programas que consomem VRAM ou instale um modelo menor. Não há troca silenciosa para CPU.
- O instalador usa HTTPS para obter o modelo selecionado, exceto na instalação offline. Na edição pública, áudio, detecção de fala, reconhecimento e legendas são processados localmente.

### O que foi testado

O desenvolvimento incluiu testes de reconhecimento com Small e Large v3 na RTX 5070 Ti, áudio sintético em inglês e captura pelo VB-CABLE. O caminho de CPU foi testado simulando ausência de GPU dedicada. A compatibilidade física com placas AMD, Intel e outras NVIDIA ainda precisa de validação. Tiny, Base, Medium e Turbo também precisam de validação individual. A precisão e a latência variam com o áudio, o modelo e o equipamento.

## Personalização

![Fonte Georgia em negrito e itálico com prévia](assets/fonte.png)

| Aba | Ajustes |
|---|---|
| Áudio | Saída do PC, microfone ou cabo virtual, idioma, modelo e atalho |
| Ritmo | Linhas, leitura mínima, duração dos blocos, pausa, espaçamento, direção e filtro de voz |
| Fonte | Família instalada no Windows, tamanho, alinhamento, negrito, itálico, cor e opacidade do texto e do fundo, cantos arredondados |
| Efeitos | Cor, espessura e opacidade do contorno. Cor, distância, intensidade e suavidade da sombra |
| Tela | Monitor, posição, largura, arraste e cor do tema |

A prévia do painel acompanha os ajustes. Clique em **Prévia** para ver a animação sobre o monitor escolhido. Use **Destravar e arrastar** na aba **Tela** para posicionar a legenda e depois **Salvar**.

<details>
<summary>Ver os controles de efeitos e ritmo</summary>

![Contorno e sombra da legenda](assets/efeitos.png)

![Controles de tempo, rolagem e detecção de fala](assets/ritmo.png)

</details>

## Solução de problemas

**Aparecem frases durante música ou barulho.** Em **Ritmo → Filtro de voz**, use **Forte**. O detector de voz analisa o áudio antes do Whisper. A opção Equilibrado preserva mais diálogos. O modo Forte pode perder falas curtas, distantes ou sussurradas. Voz cantada, conversas ao fundo e sons parecidos com fala ainda podem gerar texto incorreto.

**A legenda atrasa.** Espere o carregamento inicial. Comece com áudio mínimo de 0,4 s, máximo de 2 s, pausa de 0,3 s e cinco linhas. Cada linha permanece por pelo menos 4 s após sua última palavra e desaparece gradualmente. Se todas as linhas estiverem ocupadas, a próxima espera espaço. Para reduzir a fila, aumente o número de linhas ou diminua a leitura mínima.

**A tradução muda o sentido ou inventa o fim de uma frase.** Para fala contínua em português, experimente **Idioma falado → Português** e **Ritmo → Áudio máximo → 4,8 s**. Uma pausa de 0,3 s ainda encerra o bloco mais cedo. No limite, o app procura um ponto silencioso no último trecho e guarda o restante para a próxima legenda. Blocos maiores podem aumentar o atraso durante falas sem pausa.

Use **Original** para conferir o que o Whisper entendeu. **English** usa a tradução direta do Whisper. Se você trocar de série, confira o idioma na barra de status depois de aplicar os ajustes. Um idioma fixado para uma chamada anterior pode distorcer as legendas.

**Séries turcas na edição CUDA.** Selecione **Türkçe** em **Idioma falado** e **English · Gemma 4** em **Legendas**. O Whisper transcreve o turco e o Gemma traduz o texto para inglês localmente. Esse modo usa mais memória de vídeo e espera a transcrição do bloco antes de começar a tradução. Para comparar, volte para **English**. Se uma fala já sair errada em **Original**, o tradutor pode repetir o erro.

O modo com Gemma requer o modelo GGUF e o llama-server configurados na edição CUDA. O instalador público oferece **Original** e **English**. Com português selecionado na entrada e na saída, a edição CUDA transcreve diretamente.

**O volume não se mexe.** Confirme a saída usada pelo programa que está reproduzindo o som. No VB-CABLE, selecione **CABLE Input** para capturar a saída ou **CABLE Output** como entrada. Clique em **Atualizar canais** após conectar um dispositivo.

**O instalador não baixa o modelo.** Use o link da tabela e a instalação offline. Se a verificação falhar, descarte o arquivo incompleto e faça novo download. O instalador não possui assinatura digital. O arquivo `SHA256SUMS.txt` publicado com cada versão permite conferir a integridade do download.

## Para desenvolvedores

Consulte [compilação, testes e publicação](BUILD.md). A edição pública usa Windows ML. A edição de desenvolvimento CUDA mantém o suporte opcional a Gemma via llama.cpp para outros idiomas de destino.

[Whisper](https://github.com/openai/whisper) · [Silero VAD](https://github.com/snakers4/silero-vad) · [Windows ML](https://learn.microsoft.com/windows/ai/windows-ml/) · [Licença Whisper](notices/Whisper-LICENSE.txt) · [Licença Silero](notices/Silero-LICENSE.txt)

