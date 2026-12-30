"""Anadolu Faz 2 (2. dilim) — eşli cihazlar üstünden pano kanalı.

Kanal, `clipboard_proto` durum makinesini `pairing_store` kimlik
doğrulamasıyla sarar: eşlenmemiş ya da sırrı tutmayan cihazın mesajı
hiç işlenmez; köken kimliği beyan edilen cihazla uyuşmak zorundadır.
Taşıma (soket/TLS) bu sınıfın dışında tutulur; bir sonraki dilim
daemon uçlarını bu arayüze bağlar.
"""
from __future__ import annotations

from . import clipboard_proto as cp


class PairedChannel:
    def __init__(self, store, own_id: str):
        self.store = store
        self.sync = cp.ClipboardSync(own_id)

    def outgoing(self, text: str) -> bytes | None:
        """Yerel pano değişimini çerçeveli bayta çevirir (yankıda None)."""
        message = self.sync.note_local(text)
        if message is None:
            return None
        return cp.frame(cp.encode_message(message))

    def receive_payload(self, payload: bytes, device_id: str, secret: str) -> str | None:
        """Gelen yükü doğrular ve işler. Uygulanacak metin ya da None döner.

        Kimlik doğrulama başarısızsa PermissionError yükseltilir;
        protokol düzeyinde bozuk mesajlar ValueError verir (çağıran loglar).
        """
        if not self.store.authenticate(device_id, secret):
            raise PermissionError("Eşli cihaz doğrulanamadı")
        message = cp.parse_message(payload)
        if message["origin"] != device_id:
            raise PermissionError("Köken cihaz kimliği beyanla uyuşmuyor")
        return self.sync.receive(message)
