# Compilação e publicação

## Edição pública para Windows x64

A interface é Win32/C++17. A captura usa WASAPI. Windows ML executa o filtro de fala e o Whisper, com DirectML na GPU dedicada. A distribuição usa o runtime do Windows e o runtime C++ estático.

### Preparar o ambiente de desenvolvimento

- Visual Studio 2022 Community com a carga de trabalho C++ para desktop e o Windows SDK 10.0.26100. Se necessário, ajuste o caminho de VsDevCmd.bat em build.cmd e package.cmd.
- Python com NumPy, PyTorch e openai-whisper. A preparação foi testada com PyTorch 2.8.0, openai-whisper 20250625 e os arquivos de vocabulário e filtros de Mel do pacote Whisper. Essas dependências são usadas na preparação do instalador.
- O repositório inclui o filtro de fala convertido. Para reproduzi-lo a partir da versão 6 do Silero VAD distribuída em faster-whisper, execute `python tools/voice_graph.py CAMINHO_PARA_silero_vad_v6.onnx`. A conversão reorganiza os pesos em um grafo estático de 32 ms, com estado recorrente e 64 amostras de contexto. A licença acompanha o modelo.

### Gerar o pacote

Na raiz do projeto, execute `package.cmd`. O script chama `build.cmd`, compila o aplicativo, gera as estruturas ONNX sem os pesos do Whisper e monta o instalador com os vocabulários, o filtro de fala, as licenças e o programa. Não publique o executável de build/public isoladamente.

| Saída | Uso |
|---|---|
| `dist/WinterTranslate-Setup-x64.exe` | Instalador com seleção de modelo |
| `dist/SHA256SUMS.txt` | Verificação do instalador publicado |

Os downloads usam os links HTTPS oficiais listados em [models.hpp](models.hpp). Após verificar o SHA-256, o instalador lê os dados dos tensores do arquivo .pt, sem executar código Python do checkpoint. Ele monta os grafos de cada etapa em FP32. Os modelos maiores são divididos em sessões para manter os grafos abaixo de 2 GB. Novos checkpoints exigem validação de layout, vocabulário, formato, tamanho e hash.

### Testes antes de uma release

1. Copie o instalador para uma pasta vazia com um arquivo oficial, por exemplo `small.pt`. Execute `WinterTranslate-Setup-x64.exe --verify-package` e aguarde a saída do processo. O código 0 indica extração e conversão bem-sucedidas na subpasta verification. Essa pasta precisa estar ausente antes do teste. O modo de verificação não cria atalhos nem baixa modelos.
2. Para testar o reconhecimento, execute o aplicativo extraído com `--test CAMINHO_DO_AUDIO.f32 English`. A entrada deve ser PCM mono, float32, 16 kHz, até 30 segundos. Confira build/test-result.txt ao lado do programa. Essa rota mede reconhecimento sem captura e sem o filtro de voz.
3. Em um terminal x64 do Visual Studio, compile os testes abaixo. Execute os binários na raiz para localizar a pasta assets. O teste de voz requer uma gravação de fala clara com alguns segundos.

```bat
cl /nologo /std:c++17 /utf-8 /EHsc /DUNICODE /D_UNICODE tools\test_captions.cpp /Fe:test_captions.exe /link gdiplus.lib user32.lib gdi32.lib
test_captions.exe
cl /nologo /std:c++17 /utf-8 /EHsc /O2 /DUNICODE /D_UNICODE tools\test_voice.cpp /Fe:test_voice.exe /link windowsapp.lib
test_voice.exe fala.f32
```

4. Verifique a captura com um cabo virtual, a progressão das palavras, o tempo de leitura, o filtro de música e as opções de fonte. Em um computador sem GPU dedicada, confirme que cancelar o aviso mantém a sessão pausada. Para simular essa máquina, compile main.cpp com WT_PUBLIC e WT_TEST_NO_GPU apenas no build de teste.
5. Antes de declarar compatibilidade com um novo equipamento ou modelo, teste o próprio instalador em uma máquina limpa. Verifique o download online, instalação offline, cancelamento, atalhos e remoção.

## Publicar manualmente no GitHub

Execute `upload.bat` após revisar o código, o README e a pasta dist. A primeira confirmação envia somente a lista de arquivos do projeto para a branch main. O script não usa push forçado. O repositório local deve ter o histórico compatível com o destino.

A segunda confirmação publica o instalador e seu SHA-256 como arquivos de uma release. Com GitHub CLI autenticado, o script cria a versão pelo terminal. Sem ele, abre a página de criação da release e a pasta dist para anexar os dois arquivos. O link de download no README passa a funcionar quando a release pública mais recente inclui o nome exato do instalador.

Antes de cada release, atualize a versão em `product.rc`, a variável `tag` de `upload.bat` e as notas de `CHANGELOG.md`. Recompile e execute `upload.bat --check` para validar os arquivos, a versão e o SHA-256 sem publicar. O pacote não possui assinatura Authenticode. Se assinar uma versão no futuro, adapte antes o leitor de conteúdo anexado ao executável e recalcule o SHA-256.

## Edição local CUDA

A edição de desenvolvimento usa `build.cmd cuda` com TORCH_ROOT apontando para a distribuição CUDA do LibTorch. O modelo de voz é exportado por `tools/export_whisper.py` em models/small ou models/large-v3. Essas pastas são diferentes dos grafos da edição pública.

Para configurar os caminhos locais, use as chaves TorchLib, Llama e Gemma em WinterTranslate.ini. O servidor llama.cpp para traduções opcionais roda em loopback. Os arquivos pessoais, executáveis locais, modelos Whisper e pesos do Gemma ficam fora do Git. O instalador público não inclui esse servidor nem o Gemma.

