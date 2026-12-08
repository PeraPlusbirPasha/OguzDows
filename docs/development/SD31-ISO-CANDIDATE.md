# SD31 ve ISO aday derleme yolu

Cardputer SD düzeltmesi `cardputer/RC31_SD_RECOVERY.md` içinde. Yeni firmware2.3
OğuzKöprü entegrasyonunu tamamlamaz; henüz uçtan uca ESP32 TLS/SD aktarımı yoktur.

Sandbox: root/mount yetkisi, live-build ve yetkili GitHub CLI yok. Bu yüzden burada
ISO üretilmedi ve uzaktan iş başlatıldığı iddia edilmez. İki PC live-build yapılandırması
oluşturuldu; ortak bridge_nearby.py kaynakla aynı. Pi mevcut workflow ile derlenebilir.

`scripts/windows-iso-candidate.py` dağıtılan pakette `ISO-DERLE.py` adıyla çalışır:
- Paket ve kaynak kimliğini doğrular; kullanıcının mevcut gh auth girişini kullanır.
- Kaynağı ayrı `oguzkopru-v23-sd31-aday` dalına non-force gönderir.
- `main.yml target=pc`: amd64+i386 ISO ve mevcut test kapıları.
- `raspberrypi.yml architecture=both`: armhf+arm64 IMG ve mevcut test kapıları.
- Aynı kaynak/dal/workflow koşusu varsa ikinci kez pahalı derleme başlatmaz.
- Durumu ve başarısız adımları GitHub'dan okur, başarılı artifact'leri terminalle indirir.
- İndirilen büyük dosya hash'leri RAM'e almadan akışta hesaplanır.
- main, README, site, tag, Release ve kararlı yayın varlıklarını DEĞİŞTİRMEZ.

Mevcut ürün kimliği2.2 olarak kalır; bunlar2.3 geliştirme çalışmasının ARA TEST
imajlarıdır. Dosya adını2.3 yapıp içi eski imaj dağıtılmaz. Gerçek2.3 sürüm kimliği,
aynı kaynaklı tüm cihaz entegrasyonu tamamlanınca ayrı yayın kapısında yükseltilir.
