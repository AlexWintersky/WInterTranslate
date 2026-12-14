"""One-time conversion of existing OpenAI Whisper weights for native LibTorch."""
import argparse
import struct
from pathlib import Path

import torch
import whisper
from torch import nn
from whisper.audio import mel_filters
from whisper.tokenizer import get_tokenizer

class Encoder(nn.Module):
    def __init__(self, model):
        super().__init__()
        self.encoder = model.encoder
        self.keys = nn.ModuleList(b.cross_attn.key for b in model.decoder.blocks)
        self.values = nn.ModuleList(b.cross_attn.value for b in model.decoder.blocks)
        self.register_buffer("filters", mel_filters(model.device, model.dims.n_mels))
        self.register_buffer("window", torch.hann_window(400, device=model.device))

    def forward(self, pcm):
        spectrum = torch.stft(pcm, 400, 160, window=self.window, return_complex=True)
        logmel = (self.filters @ torch.view_as_real(spectrum[..., :-1]).square().sum(-1)).clamp_min(1e-10).log10()
        audio = self.encoder(((torch.maximum(logmel, logmel.max()-8)+4)/4).to(self.encoder.conv1.weight.dtype).unsqueeze(0))
        return torch.stack([layer(audio) for layer in self.keys]), torch.stack([layer(audio) for layer in self.values])

class Decoder(nn.Module):
    def __init__(self, model):
        super().__init__()
        self.decoder = model.decoder

    def forward(self, ids, keys, values):
        d = self.decoder
        x = (d.token_embedding(ids) + d.positional_embedding[:ids.size(1)]).to(d.token_embedding.weight.dtype)
        for i, b in enumerate(d.blocks):
            x = x + b.attn(b.attn_ln(x), mask=d.mask)[0]
            attn = b.cross_attn
            cross, _ = attn.qkv_attention(attn.query(b.cross_attn_ln(x)), keys[i], values[i])
            x = x + attn.out(cross)
            x = x + b.mlp(b.mlp_ln(x))
        return (d.ln(x)[:, -1] @ d.token_embedding.weight.T).float().flatten()

def export(model_path, folder, device="cuda"):
    folder.mkdir(parents=True, exist_ok=True)
    model = whisper.load_model(str(model_path), device=device).eval()
    if device == "cuda":
        model.half()
    for layer in model.modules():
        if isinstance(layer, nn.LayerNorm):
            layer.float()
    tok = get_tokenizer(True, num_languages=model.num_languages)
    with torch.no_grad():
        pcm = torch.zeros(480000, device=device)
        encoder = Encoder(model).eval()
        enc = torch.jit.trace(encoder, pcm, check_trace=False)
        enc = torch.jit.freeze(enc.eval())
        enc.save(str(folder / "encoder.pt"))
        keys, values = enc(pcm)
        whisper.model.MultiHeadAttention.use_sdpa = False
        decoder = Decoder(model).eval()
        fn = torch.jit.trace(decoder, (torch.tensor([[tok.sot]*4], device=device), keys, values), check_trace=False)
        torch.jit.freeze(fn.eval()).save(str(folder / "decoder.pt"))
    with (folder / "tokens.bin").open("wb") as f:
        def integer(n):
            f.write(struct.pack("<i", n))
        for n in (tok.eot, tok.sot, tok.translate, tok.transcribe, tok.no_timestamps, tok.no_speech, len(tok.all_language_tokens)):
            integer(n)
        for n in tok.all_language_tokens:
            integer(n)
        for i in range(tok.eot):
            val = tok.encoding.decode_single_token_bytes(i)
            integer(len(val))
            f.write(val)

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("model", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--device",choices=("cpu","cuda"),default="cuda")
    args = parser.parse_args()
    export(args.model, args.output, args.device)


