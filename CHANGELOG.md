# WinterTranslate 1.1.1

- O carregamento na GPU começa quando o painel abre. A captura das legendas continua sob seu controle.
- Pausar e retomar, trocar idiomas, ajustar o ritmo e mudar de dispositivo preservam os modelos carregados.
- O aplicativo descarta resultados atrasados da configuração anterior. Trocar o modelo de reconhecimento substitui apenas o Whisper.
- Na edição CUDA, o Gemma 4 permanece carregado após o primeiro uso. Para liberar a memória, use **Sair** na bandeja.

# WinterTranslate 1.1.0

## Instalador para Windows x64

- Ao atingir o limite de áudio, o app procura uma pausa próxima para evitar cortar palavras. O trecho restante segue para a próxima legenda.
- O painel e o título da janela agora mostram o idioma de entrada selecionado durante a captura. Ao trocar de vídeo, confira se a seleção ainda corresponde ao áudio.
- O instalador e o aplicativo mostram a versão nas propriedades do arquivo.

Baixe **WinterTranslate-Setup-x64.exe** e escolha um modelo Whisper. Para instalar offline, coloque o arquivo oficial `.pt` ao lado do instalador. O instalador oferece **Original** para transcrição e **English** para tradução direta. O modelo Turbo só permite transcrição.

## Edição CUDA para desenvolvedores

- A opção **English · Gemma 4** separa o reconhecimento da fala e a tradução. Para séries turcas, selecione **Türkçe** como idioma falado. Esse modo precisa de mais memória de vídeo e pode aumentar o atraso.
- O tradutor recebe o diálogo como texto delimitado e usa uma resposta estruturada para reduzir comentários e respostas indevidas a perguntas.
- Com português selecionado na entrada e na saída, o app transcreve a fala diretamente.

Essa edição exige configuração local do LibTorch CUDA, llama.cpp e dos modelos. O instalador público não inclui o Gemma 4.
