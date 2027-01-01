// OğuzDows Anadolu panel düzeni: Kullanıcı "Panelleri ekle > OğuzDows Anadolu
// paneli" ile veya ilk açılışta bu düzeni alır. Logo = /usr/share/icons/
// hicolor/scalable/apps/oguzdows.svg (Ay Yıldız).
var panel = new Panel;
panel.location = "bottom";
panel.height = 44;
panel.alignment = "center";

var kickoff = panel.addWidget("org.kde.plasma.kickoff");
kickoff.currentConfigGroup = ["General"];
kickoff.writeConfig("icon", "oguzdows");
kickoff.writeConfig("systemFavorites", "suspend,hibernate,reboot,shutdown");
kickoff.writeConfig("customButtonImage", "");

panel.addWidget("org.kde.plasma.pager");

var tasks = panel.addWidget("org.kde.plasma.icontasks");
tasks.currentConfigGroup = ["General"];
tasks.writeConfig("launcherList", [
    "applications:systemsettings.desktop",
    "applications:org.kde.dolphin.desktop",
    "applications:org.kde.konsole.desktop",
    "applications:firefox-esr.desktop"
]);

panel.addWidget("org.kde.plasma.marginsseparator");

var tray = panel.addWidget("org.kde.plasma.systemtray");
tray.currentConfigGroup = ["General"];
tray.writeConfig("shownItems", [
    "org.kde.plasma.volume",
    "org.kde.plasma.networkmanagement",
    "org.kde.plasma.battery",
    "org.kde.plasma.notifications"
]);
// bluedevil ve Fcitx ISO'da yokken bluetooth/klavye-yöntemi applet'leri
// ilk açılışta hata verir; tepsi listesi kurulu paketlerle sınırlanır.
tray.writeConfig("extraItems", [
    "org.kde.plasma.keyboardlayout",
    "org.kde.plasma.battery",
    "org.kde.plasma.clipboard",
    "org.kde.plasma.devicenotifier",
    "org.kde.plasma.mediacontroller",
    "org.kde.plasma.networkmanagement",
    "org.kde.plasma.notifications",
    "org.kde.plasma.volume"
]);

var clock = panel.addWidget("org.kde.plasma.digitalclock");
clock.currentConfigGroup = ["Appearance"];
clock.writeConfig("use24hFormat", 2);
clock.writeConfig("dateFormat", "shortDate");
clock.writeConfig("showDate", true);
clock.writeConfig("timezone", "Europe/Istanbul");

panel.addWidget("org.kde.plasma.showdesktop");
