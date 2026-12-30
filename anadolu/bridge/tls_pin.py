"""Anadolu Faz 2 (6. dilim) — pano gönderiminde TLS parmak izi doğrulaması.

Ayrım bilinçli korunur:
- `fp` (pairing yükü) kimlik parmak izidir; iki ekranda karşılaştırılır ve
  eşleme özetine girer.
- `pin` (eşleme kaydında saklanan, isteğe bağlı) karşı cihazın TLS
  sertifikasının SHA-256 özetidir. Kayıtta pin varsa gönderim, el sıkışma
  sonrası ve herhangi bir başlık/gövde gönderilmeden önce doğrulanır;
  uyuşmazlıkta bağlantı kapatılır (fail-closed). Pin yoksa eski prototip
  davranışı sürer; bu geçici sınır belgelenir, yeni eşlemelerde pin
  verilmesi beklenir.

Not: Ana hat köprü sertifikaları oturumluk üretilir; pin değişirse kayıt
yenilenmelidir (eşlemeyi kaldırıp yeniden kurmak). Bu modül taşıma
büyütmez: küçük bir HTTPS POST istemcisidir.
"""
from __future__ import annotations

import hashlib
import hmac
import http.client
import re
import socket
import ssl

_HEX64 = re.compile(r"[a-f0-9]{64}")


def cert_pin(der: bytes) -> str:
    return hashlib.sha256(der).hexdigest()


def pins_match(expected, actual) -> bool:
    if not isinstance(expected, str) or not _HEX64.fullmatch(expected):
        return False
    return hmac.compare_digest(expected, actual)


class _PinnedHTTPSConnection(http.client.HTTPSConnection):
    def __init__(self, host, port, timeout, expected_pin):
        context = ssl._create_unverified_context()
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        super().__init__(host, port, context=context, timeout=timeout)
        self._expected_pin = expected_pin

    def connect(self):
        raw = socket.create_connection((self.host, self.port), self.timeout,
                                       self.source_address)
        raw.settimeout(self.timeout)
        self.sock = self._context.wrap_socket(raw, server_hostname=self.host)
        if self._expected_pin is not None:
            actual = cert_pin(self.sock.getpeercert(binary_form=True))
            if not pins_match(self._expected_pin, actual):
                self.sock.close()
                self.sock = None
                raise ssl.SSLError("Sertifika parmak izi eşleşmedi")


def pinned_https_post(host, port, path, body: bytes, headers: dict,
                      expected_pin=None, timeout=3) -> int:
    """Küçük HTTPS POST; pin varsa istek gövdesinden önce doğrular.

    Yanıt kodunu döner. Pin uyuşmazlığında ssl.SSLError yükseltilir ve
    sunucuya hiçbir gövde gönderilmez.
    """
    connection = _PinnedHTTPSConnection(host, port, timeout, expected_pin)
    try:
        connection.request("POST", path, body=body, headers=headers)
        response = connection.getresponse()
        response.read()
        return response.status
    finally:
        connection.close()
