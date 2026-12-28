import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:ui';
import 'package:flutter/material.dart';
import 'package:http/http.dart' as http;
import 'embedded_screen.dart';

void main() => runApp(const DexoraApp());

class DexoraApp extends StatelessWidget {
  const DexoraApp({super.key});
  @override
  Widget build(BuildContext context) => MaterialApp(
        title: 'OğuzDows Dexora',
        debugShowCheckedModeBanner: false,
        theme: ThemeData.dark(useMaterial3: true),
        home: const DexoraHome(),
      );
}

class DexoraHome extends StatefulWidget {
  const DexoraHome({super.key});
  @override
  State<DexoraHome> createState() => _DexoraHomeState();
}

class _DexoraHomeState extends State<DexoraHome> {
  static const _bridge = 'http://127.0.0.1:47556';
  static const _wps = [
    ('Anadolu Gecesi', 'assets/wallpapers/anadolu-gecesi.jpg', Color(0xFFFFD166)),
    ('Ölüdeniz', 'assets/wallpapers/oludeniz-kiyisi.jpg', Color(0xFF2EC4B6)),
    ('Pamukkale', 'assets/wallpapers/pamukkale-teraslari.jpg', Color(0xFF90E0EF)),
    ('Tuz Gölü', 'assets/wallpapers/tuz-golu-aksami.jpg', Color(0xFFFF9F68)),
    ('Vapur', 'assets/wallpapers/vapur.jpg', Color(0xFF48CAE4)),
    ('Horon', 'assets/wallpapers/horon.jpg', Color(0xFF52B788)),
    ('Halay', 'assets/wallpapers/halay.jpg', Color(0xFFFF758F)),
    ('Kilim', 'assets/wallpapers/kilim.jpg', Color(0xFFE09F3E)),
  ];
  List<Map<String, dynamic>> _apps = [];
  final List<Map<String, String>> _tabs = [];
  List<String> _notifs = [];
  String _model = '-', _ver = '-', _query = '', _track = '', _mstate = '', _toast = '';
  String? _embName;
  Offset _clkPos = const Offset(960, 100), _musPos = const Offset(900, 275), _sysPos = const Offset(900, 385), _ntfPos = const Offset(600, 100);
  int _battery = -1, _wp = 0, _setTab = 0, _posMs = 0;
  double _bright = 128;
  bool _forwarded = false, _drawer = false, _qs = false, _settings = false, _recents = false;
  bool _wifiOn = true, _btOn = false, _syncing = false, _splash = true;
  int _syncCount = 0; // 3.1 perf: agir dumpsys adimlari seyrek calisir
  List<String> _pins = [];
  File get _pinFile {
    if (Platform.isLinux) {
      final home = Platform.environment['HOME'] ?? '/tmp';
      final d = Directory('$home/.config/oguzdows-dexora');
      if (!d.existsSync()) d.createSync(recursive: true);
      return File('${d.path}/dexora_pins.json');
    }
    return File('${File(Platform.resolvedExecutable).parent.path}${Platform.pathSeparator}dexora_pins.json');
  }
  void _loadPins() { try { if (_pinFile.existsSync()) _pins = (jsonDecode(_pinFile.readAsStringSync()) as List).cast<String>(); } catch (_) {} }
  void _savePins() { try { _pinFile.writeAsStringSync(jsonEncode(_pins)); } catch (_) {} }
  DateTime _lastWifiToggle = DateTime(2000), _lastBtToggle = DateTime(2000);
  Timer? _timer, _tick;
  Color get _acc => _wps[_wp].$3;

  String _bin(String name) {
    final exe = Platform.isWindows ? '$name.exe' : name;
    final b = '${File(Platform.resolvedExecutable).parent.path}${Platform.pathSeparator}engine${Platform.pathSeparator}$exe';
    return File(b).existsSync() ? b : exe;
  }


  void _playStartup() {
    try {
      final p = '${File(Platform.resolvedExecutable).parent.path}${Platform.pathSeparator}data${Platform.pathSeparator}flutter_assets${Platform.pathSeparator}assets${Platform.pathSeparator}branding${Platform.pathSeparator}startup.wav';
      if (!File(p).existsSync()) return;
      if (Platform.isWindows) {
        Process.start('powershell', ['-NoProfile', '-WindowStyle', 'Hidden', '-c', "(New-Object Media.SoundPlayer '$p').PlaySync()"]);
      } else if (Platform.isLinux) {
        Process.start('aplay', ['-q', p]);
      }
    } catch (_) {}
    _syncing = false;
  }

  // 3.1 perf: senkron yoklamasi 4s -> 8s; agir bildirim sorgusu her 4. turda.
  @override void initState() { super.initState(); _loadPins(); _playStartup(); Future.delayed(const Duration(milliseconds: 1800), () { if (mounted) setState(() => _splash = false); }); _sync(); _timer = Timer.periodic(const Duration(seconds: 8), (_) => _sync()); _tick = Timer.periodic(const Duration(seconds: 1), (_) { if (mounted && _mstate == 'Çalıyor') setState(() => _posMs += 1000); }); }
  @override void dispose() { _timer?.cancel(); _tick?.cancel(); super.dispose(); }

  Future<String> _adb(List<String> args) async {
    final r = await Process.run(_bin('adb'), args, stdoutEncoding: null);
    final out = r.stdout;
    if (out is List<int>) return utf8.decode(out, allowMalformed: true);
    return out.toString();
  }

  Future<void> _sync() async {
    if (_syncing) return;
    _syncing = true;
    _syncCount++;
    try {
      bool bridgeOk = false;
      try {
        if (!_forwarded) { await _adb(['forward', 'tcp:47556', 'tcp:47556']); _forwarded = true; }
        final ir = await http.get(Uri.parse('$_bridge/info')).timeout(const Duration(seconds: 2));
        if (ir.statusCode == 200 && mounted) {
          final d = jsonDecode(ir.body) as Map<String, dynamic>;
          setState(() { _model = '${d['manufacturer'] ?? ''} ${d['model'] ?? 'Android'}'.trim(); _ver = '${d['android'] ?? '-'}'; _battery = (d['battery'] ?? -1) as int; });
        }
        final ar = await http.get(Uri.parse('$_bridge/apps')).timeout(const Duration(seconds: 3));
        if (ar.statusCode == 200 && mounted) {
          setState(() => _apps = (jsonDecode(ar.body)['apps'] as List).cast<Map<String, dynamic>>());
          bridgeOk = true;
        }
      } catch (_) { _forwarded = false; }

      if (!bridgeOk) {
        try {
          final pm = await _adb(['shell', 'pm', 'list', 'packages', '-3']);
          final pkgs = pm.split('\n').map((l) => l.replaceFirst('package:', '').trim()).where((x) => x.isNotEmpty).toList();
          if (pkgs.isNotEmpty && _apps.isEmpty && mounted) setState(() => _apps = pkgs.map((x) => {'pkg': x, 'name': x.split('.').last}).toList());
          final bt = await _adb(['shell', 'dumpsys', 'battery']);
          final bm = RegExp(r'level:\s*(\d+)').firstMatch(bt);
          final mv = (await _adb(['shell', 'getprop', 'ro.product.model'])).trim();
          final vv = (await _adb(['shell', 'getprop', 'ro.build.version.release'])).trim();
          if (mounted) setState(() {
            if (bm != null) _battery = int.tryParse(bm.group(1)!) ?? _battery;
            if (mv.isNotEmpty) _model = mv;
            if (vv.isNotEmpty) _ver = vv;
          });
        } catch (_) {}
      }

      try {
        final w = (await _adb(['shell', 'settings', 'get', 'global', 'wifi_on'])).trim();
        final b = (await _adb(['shell', 'settings', 'get', 'global', 'bluetooth_on'])).trim();
        final br = (await _adb(['shell', 'settings', 'get', 'system', 'screen_brightness'])).trim();
        final msText = await _adb(['shell', 'dumpsys', 'media_session']);
        final msM = RegExp(r'description=([^\n]+)').allMatches(msText).map((m) => m.group(1)!.trim()).where((x) => x.isNotEmpty && x.toLowerCase() != 'null').toList();
        final rawT = msM.isNotEmpty ? msM.first : '';
        final parts = rawT.split(',').map((e) => e.trim()).where((e) => e.isNotEmpty).toList();
        final cleanT = parts.length >= 2 ? '${parts[0]} · ${parts[1]}' : rawT;
        final trk = cleanT.length > 38 ? '${cleanT.substring(0, 38)}…' : cleanT;
        final pms = RegExp(r'position=(\d+)').allMatches(msText).map((m) => int.tryParse(m.group(1)!) ?? 0).where((v) => v > 0).toList();
        final pMs = pms.isNotEmpty ? pms.first : 0;
        final mst = (msText.contains('state=3') || msText.contains('PLAYING')) ? 'Çalıyor' : (msText.contains('state=2') || msText.contains('PAUSED') ? 'Duraklatıldı' : '');
        // 3.1 perf: bildirim dumpsys en agir sorgu; her 4. senkronda bir calisir.
        List<String> ns = _notifs;
        if (_syncCount % 4 == 1) {
          final nText = await _adb(['shell', 'dumpsys', 'notification', '--noredact']);
          ns = RegExp(r'android\.title=(?:String )?\(([^)]+)\)').allMatches(nText).map((m) => m.group(1)!.trim()).where((x) => x.isNotEmpty).toSet().take(4).toList();
        }
        final now = DateTime.now();
        if (mounted) setState(() {
          if (now.difference(_lastWifiToggle).inSeconds > 6) _wifiOn = w == '1' || w == '2';
          if (now.difference(_lastBtToggle).inSeconds > 6) _btOn = b == '1';
          _bright = (double.tryParse(br) ?? _bright).clamp(1, 255);
          _notifs = ns;
          _track = trk;
          _mstate = mst;
          if (trk != _track || mst != _mstate || (pMs - _posMs).abs() > 2500 || pMs == 0) _posMs = pMs;
        });
      } catch (_) {}
    } finally {
      _syncing = false;
    }
  }

  Future<void> _setWifi(bool v) async { _lastWifiToggle = DateTime.now(); setState(() => _wifiOn = v); await Process.run(_bin('adb'), ['shell', 'svc', 'wifi', v ? 'enable' : 'disable']); }
  Future<void> _setBt(bool v) async { _lastBtToggle = DateTime.now(); setState(() => _btOn = v); await Process.run(_bin('adb'), ['shell', 'svc', 'bluetooth', v ? 'enable' : 'disable']); }
  Future<void> _openApp(String pkg, String name) async {
    if (pkg.isNotEmpty) { bool ok = false; try { final r = await http.get(Uri.parse('$_bridge/launch?pkg=${Uri.encodeComponent(pkg)}')).timeout(const Duration(seconds: 2)); ok = r.statusCode == 200; } catch (_) {} if (!ok) { await Process.run(_bin('adb'), ['shell', 'monkey', '-p', pkg, '-c', 'android.intent.category.LAUNCHER', '1']); } }
    setState(() { if (pkg.isNotEmpty && !_tabs.any((t) => t['pkg'] == pkg)) _tabs.add({'pkg': pkg, 'name': name}); _embName = name.isEmpty ? 'Ekran' : name; _drawer = false; _recents = false; _toast = '${name.isEmpty ? 'Ekran' : name} açılıyor…'; });
    Future.delayed(const Duration(seconds: 2), () { if (mounted) setState(() => _toast = ''); });
  }

  Widget _glass(Widget child, {EdgeInsets padding = const EdgeInsets.all(14), double radius = 20, double alpha = 0.42}) =>
      ClipRRect(borderRadius: BorderRadius.circular(radius), child: BackdropFilter(filter: ImageFilter.blur(sigmaX: 8, sigmaY: 8), child: Container(padding: padding, decoration: BoxDecoration(color: Colors.black.withOpacity(alpha), borderRadius: BorderRadius.circular(radius), border: Border.all(color: Colors.white24)), child: child)));

  Widget _buildSettings() {
    final tabs = ['Bağlantılar', 'Ekran & Tema', 'Ses', 'Cihaz'];
    return SizedBox(width: 580, height: 340, child: _glass(Row(children: [
      SizedBox(width: 150, child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
        Text('Ayarlar', style: TextStyle(fontSize: 18, fontWeight: FontWeight.w700, color: _acc)),
        const SizedBox(height: 12),
        ...List.generate(tabs.length, (i) => ListTile(dense: true, selected: _setTab == i, selectedTileColor: _acc.withOpacity(0.18), shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(10)), title: Text(tabs[i], style: TextStyle(color: _setTab == i ? _acc : Colors.white, fontSize: 13)), onTap: () => setState(() => _setTab = i))),
      ])),
      const VerticalDivider(color: Colors.white12, width: 24),
      Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
        Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [Text(tabs[_setTab], style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600, color: Colors.white)), IconButton(icon: const Icon(Icons.close, size: 18), onPressed: () => setState(() => _settings = false))]),
        const SizedBox(height: 8),
        if (_setTab == 0) ...[
          SwitchListTile(contentPadding: EdgeInsets.zero, activeColor: _acc, title: const Text('Wi-Fi'), value: _wifiOn, onChanged: _setWifi),
          SwitchListTile(contentPadding: EdgeInsets.zero, activeColor: _acc, title: const Text('Bluetooth'), value: _btOn, onChanged: _setBt),
        ] else if (_setTab == 1) ...[
          const Text('Parlaklık', style: TextStyle(fontSize: 12.5, color: Colors.white70)),
          Slider(value: _bright, min: 1, max: 255, activeColor: _acc, onChanged: (v) { setState(() => _bright = v); Process.run(_bin('adb'), ['shell', 'settings', 'put', 'system', 'screen_brightness', '${v.round()}']); }),
          const SizedBox(height: 6),
          const Text('OğuzDows Duvar Kağıtları', style: TextStyle(fontSize: 12.5, color: Colors.white70)),
          const SizedBox(height: 8),
          Wrap(spacing: 8, runSpacing: 8, children: List.generate(_wps.length, (i) => GestureDetector(onTap: () => setState(() => _wp = i), child: AnimatedContainer(duration: const Duration(milliseconds: 220), width: 78, height: 44, decoration: BoxDecoration(image: DecorationImage(image: AssetImage(_wps[i].$2), fit: BoxFit.cover), borderRadius: BorderRadius.circular(10), border: Border.all(color: _wp == i ? _acc : Colors.white24, width: _wp == i ? 2.5 : 1)))))),
        ] else if (_setTab == 2) ...[
          Row(children: [FilledButton.tonal(onPressed: () => Process.run(_bin('adb'), ['shell', 'input', 'keyevent', '24']), child: const Text('Ses +')), const SizedBox(width: 8), FilledButton.tonal(onPressed: () => Process.run(_bin('adb'), ['shell', 'input', 'keyevent', '25']), child: const Text('Ses -')), const SizedBox(width: 8), FilledButton.tonal(onPressed: () => Process.run(_bin('adb'), ['shell', 'input', 'keyevent', '164']), child: const Text('Sessiz'))]),
        ] else ...[
          Text('Model: $_model', style: const TextStyle(color: Colors.white)),
          const SizedBox(height: 6),
          Text('Android: $_ver', style: const TextStyle(color: Colors.white70)),
          const SizedBox(height: 6),
          Text('Pil: ${_battery >= 0 ? '%$_battery' : '-'}', style: const TextStyle(color: Colors.white70)),
          const SizedBox(height: 6),
          Text('Yüklü uygulama: ${_apps.length}', style: const TextStyle(color: Colors.white70)),
        ],
      ])),
    ]), alpha: 0.62));
  }

  @override Widget build(BuildContext context) {
    final sz = MediaQuery.of(context).size;
    double cx(double x, double w) => x.clamp(12.0, (sz.width - w - 12.0).clamp(12.0, 4000.0));
    double cy(double y, double h) => y.clamp(72.0, (sz.height - h - 78.0).clamp(72.0, 4000.0));
    final filtered = _apps.where((a) => _query.isEmpty || (a['name'] ?? '').toString().toLowerCase().contains(_query.toLowerCase())).toList();
    final major = int.tryParse(_ver.split('.').first) ?? 0;
    return Scaffold(body: AnimatedContainer(
      duration: const Duration(milliseconds: 350),
      decoration: BoxDecoration(image: DecorationImage(image: AssetImage(_wps[_wp].$2), fit: BoxFit.cover)),
      child: SafeArea(child: Stack(children: [
        Padding(padding: const EdgeInsets.fromLTRB(20, 16, 20, 76), child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
            Text('OğuzDows Dexora 1.0.0', style: TextStyle(fontSize: 22, fontWeight: FontWeight.w700, color: _acc, shadows: const [Shadow(color: Colors.black87, blurRadius: 8)])),
            Row(children: [FilledButton.tonalIcon(onPressed: () async { await Process.run(_bin('adb'), ['shell', 'am', 'start', '-n', 'org.oguzdows.launcher.debug/org.oguzdows.launcher.MainActivity']); Future.delayed(const Duration(seconds: 2), _sync); }, icon: const Icon(Icons.link, size: 16), label: const Text('Köprü')), const SizedBox(width: 8), FilledButton.icon(style: FilledButton.styleFrom(backgroundColor: _acc, foregroundColor: Colors.black), onPressed: _sync, icon: const Icon(Icons.refresh, size: 17), label: const Text('Yenile'))]),
          ]),
          const SizedBox(height: 12),
          TextField(onChanged: (v) => setState(() { _query = v; if (v.isNotEmpty) { _drawer = true; _embName = null; } }), decoration: InputDecoration(hintText: 'Uygulama ara', prefixIcon: const Icon(Icons.search), filled: true, fillColor: Colors.black.withOpacity(0.42), border: OutlineInputBorder(borderRadius: BorderRadius.circular(18), borderSide: BorderSide.none))),
          const SizedBox(height: 14),
          Expanded(child: AnimatedSwitcher(duration: const Duration(milliseconds: 220), child: _embName != null
              ? EmbeddedAndroidScreen(key: const ValueKey('emb'), adbPath: _bin('adb'), scrcpyPath: _bin('scrcpy'), serverJar: '', title: _embName!, pkg: _tabs.isNotEmpty ? (_tabs.last['pkg'] ?? '') : '', allowAudio: major >= 11, multiWindow: major >= 10, onClose: () => setState(() => _embName = null))
              : !_drawer
                  ? Row(key: const ValueKey('desk'), crossAxisAlignment: CrossAxisAlignment.start, children: [
                      SizedBox(width: 340, child: Wrap(spacing: 12, runSpacing: 16, children: [
                        ...(_pinFile.existsSync() ? _apps.where((a) => _pins.contains(a['pkg'].toString())).toList() : _apps.take(8).toList()).map((a) {
                          final pk = a['pkg'].toString(); final nm = a['name'].toString();
                          return SizedBox(width: 96, child: Stack(children: [
                            InkWell(borderRadius: BorderRadius.circular(14), onTap: () => _openApp(pk, nm), child: Padding(padding: const EdgeInsets.all(6), child: Column(mainAxisSize: MainAxisSize.min, children: [
                              ClipRRect(borderRadius: BorderRadius.circular(14), child: Image.network('$_bridge/icon?pkg=${Uri.encodeComponent(pk)}', width: 48, height: 48, fit: BoxFit.cover, errorBuilder: (_, __, ___) => Icon(Icons.apps, size: 48, color: _acc))),
                              const SizedBox(height: 4), Text(nm, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 11.5, color: Colors.white, shadows: [Shadow(color: Colors.black87, blurRadius: 6)])),
                            ]))),
                            Positioned(right: 0, top: 0, child: InkWell(onTap: () { setState(() { if (!_pinFile.existsSync()) _pins = _apps.take(8).map((x) => x['pkg'].toString()).toList(); _pins.remove(pk); _savePins(); }); }, child: Container(padding: const EdgeInsets.all(2), decoration: const BoxDecoration(color: Colors.black54, shape: BoxShape.circle), child: const Icon(Icons.close, size: 13, color: Colors.white70)))),
                          ]));
                        }),
                        SizedBox(width: 96, child: InkWell(borderRadius: BorderRadius.circular(14), onTap: () async {
                          if (!_pinFile.existsSync()) _pins = _apps.take(8).map((x) => x['pkg'].toString()).toList();
                          await showDialog(context: context, builder: (ctx) => StatefulBuilder(builder: (ctx, setD) => AlertDialog(
                            backgroundColor: const Color(0xFF141824),
                            title: Text('Masaüstü Kısayolları', style: TextStyle(color: _acc, fontSize: 16)),
                            content: SizedBox(width: 340, height: 360, child: ListView(children: _apps.map((a) {
                              final pk = a['pkg'].toString(); final nm = a['name'].toString();
                              return CheckboxListTile(dense: true, activeColor: _acc, title: Text(nm, style: const TextStyle(color: Colors.white, fontSize: 13)), value: _pins.contains(pk), onChanged: (v) { setD(() {}); setState(() { if (v == true) { if (!_pins.contains(pk)) _pins.add(pk); } else { _pins.remove(pk); } _savePins(); }); });
                            }).toList())),
                            actions: [TextButton(onPressed: () => Navigator.pop(ctx), child: const Text('Tamam'))],
                          )));
                        }, child: Padding(padding: const EdgeInsets.all(6), child: Column(mainAxisSize: MainAxisSize.min, children: [
                          Container(width: 48, height: 48, decoration: BoxDecoration(color: Colors.black38, borderRadius: BorderRadius.circular(14), border: Border.all(color: Colors.white30)), child: Icon(Icons.add, color: _acc, size: 28)),
                          const SizedBox(height: 4), const Text('Ekle', style: TextStyle(fontSize: 11.5, color: Colors.white)),
                        ])))),
                      ])),
                      const Spacer(),
                      const SizedBox.shrink(), // static card replaced by draggable widget
                      if (false) _glass(Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
                        Text('${DateTime.now().hour.toString().padLeft(2, '0')}:${DateTime.now().minute.toString().padLeft(2, '0')}', style: const TextStyle(fontSize: 48, fontWeight: FontWeight.w200, color: Colors.white)),
                        Text(_apps.isEmpty ? 'Bağlantı bekleniyor' : '${_apps.length} uygulama hazır', style: const TextStyle(fontSize: 13, color: Colors.white70)),
                        const SizedBox(height: 12),
                        FilledButton.icon(style: FilledButton.styleFrom(backgroundColor: _acc, foregroundColor: Colors.black), onPressed: () => _openApp('', 'Ekran'), icon: const Icon(Icons.cast, size: 17), label: const Text('Canlı Ekran')),
                      ]), padding: const EdgeInsets.all(20), alpha: 0.36),
                    ])
                  : GridView.builder(key: const ValueKey('grid'), gridDelegate: const SliverGridDelegateWithMaxCrossAxisExtent(maxCrossAxisExtent: 112, mainAxisSpacing: 12, crossAxisSpacing: 12, childAspectRatio: 0.88), itemCount: filtered.length, itemBuilder: (_, i) {
                      final a = filtered[i]; final pk = a['pkg'].toString(); final nm = a['name'].toString();
                      return InkWell(borderRadius: BorderRadius.circular(14), onTap: () => _openApp(pk, nm), child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                        ClipRRect(borderRadius: BorderRadius.circular(14), child: Image.network('$_bridge/icon?pkg=${Uri.encodeComponent(pk)}', width: 52, height: 52, fit: BoxFit.cover, errorBuilder: (_, __, ___) => Icon(Icons.apps, size: 52, color: _acc))),
                        const SizedBox(height: 6), Text(nm, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 12, color: Colors.white, shadows: [Shadow(color: Colors.black87, blurRadius: 6)])),
                      ]));
                    }))),
        ])),
        if (_recents) Positioned(left: 20, bottom: 72, child: _glass(_tabs.isEmpty ? const Text('Açık sekme yok', style: TextStyle(color: Colors.white70)) : Wrap(spacing: 8, runSpacing: 8, children: _tabs.map((t) => InputChip(avatar: Image.network('$_bridge/icon?pkg=${Uri.encodeComponent(t['pkg']!)}', width: 18, height: 18, errorBuilder: (_, __, ___) => const Icon(Icons.apps, size: 16)), label: Text(t['name']!), onPressed: () => _openApp(t['pkg']!, t['name']!), onDeleted: () { Process.run(_bin('adb'), ['shell', 'am', 'force-stop', t['pkg']!]); setState(() { _tabs.remove(t); if (_embName == t['name']) _embName = null; }); })).toList()), alpha: 0.56)),
        if (_settings) Positioned.fill(child: Container(color: Colors.black26, child: Center(child: _buildSettings()))),
        if (_qs) Positioned(right: 20, bottom: 72, width: 310, child: _glass(Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          Wrap(spacing: 8, runSpacing: 8, children: [
            FilterChip(selected: _wifiOn, selectedColor: _acc.withOpacity(0.35), label: const Text('Wi-Fi'), onSelected: _setWifi),
            FilterChip(selected: _btOn, selectedColor: _acc.withOpacity(0.35), label: const Text('Bluetooth'), onSelected: _setBt),
            ActionChip(label: const Text('Ayarlar'), onPressed: () => setState(() { _settings = true; _qs = false; })),
          ]),
          Slider(value: _bright, min: 1, max: 255, activeColor: _acc, onChanged: (v) { setState(() => _bright = v); Process.run(_bin('adb'), ['shell', 'settings', 'put', 'system', 'screen_brightness', '${v.round()}']); }),
          if (_notifs.isNotEmpty) ...[const Text('Bildirimler', style: TextStyle(fontSize: 12, color: Colors.white70)), const SizedBox(height: 6), ..._notifs.map((n) => Container(width: double.infinity, margin: const EdgeInsets.only(bottom: 6), padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 7), decoration: BoxDecoration(color: Colors.black.withOpacity(0.45), borderRadius: BorderRadius.circular(12), border: Border.all(color: Colors.white12)), child: Text(n, maxLines: 2, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 12, color: Colors.white))))],
        ]), alpha: 0.5)),
        if (!_drawer && !_settings && _embName == null) Positioned(left: cx(_clkPos.dx, 200), top: cy(_clkPos.dy, 150), child: GestureDetector(onPanUpdate: (d) => setState(() => _clkPos += d.delta), child: _glass(Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [Text('${DateTime.now().hour.toString().padLeft(2, '0')}:${DateTime.now().minute.toString().padLeft(2, '0')}', style: const TextStyle(fontSize: 44, fontWeight: FontWeight.w200, color: Colors.white)), Text('${_apps.length} uygulama hazır', style: const TextStyle(fontSize: 12, color: Colors.white70)), const SizedBox(height: 8), FilledButton.icon(style: FilledButton.styleFrom(backgroundColor: _acc, foregroundColor: Colors.black), onPressed: () => _openApp('', 'Ekran'), icon: const Icon(Icons.cast, size: 16), label: const Text('Canlı Ekran'))]), padding: const EdgeInsets.all(16), alpha: 0.42))),
        if (!_drawer && !_settings) Positioned(left: cx(_musPos.dx, 269), top: cy(_musPos.dy, 90), child: GestureDetector(onPanUpdate: (d) => setState(() => _musPos += d.delta), child: _glass(SizedBox(width: 245, child: Row(children: [Container(width: 44, height: 44, decoration: BoxDecoration(color: _acc.withOpacity(0.28), borderRadius: BorderRadius.circular(12)), child: Icon(Icons.music_note, color: _acc)), const SizedBox(width: 10), Expanded(child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [Text(_track.isEmpty ? 'Medya bekleniyor' : _track, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 12.5, fontWeight: FontWeight.w600, color: Colors.white)), const SizedBox(height: 5), Row(children: [Expanded(child: ClipRRect(borderRadius: BorderRadius.circular(4), child: LinearProgressIndicator(value: _posMs > 0 ? ((_posMs % 240000) / 240000.0) : 0.0, minHeight: 3.5, backgroundColor: Colors.white24, valueColor: AlwaysStoppedAnimation(_acc)))), const SizedBox(width: 6), Text('${(_posMs ~/ 60000).toString().padLeft(2, '0')}:${((_posMs ~/ 1000) % 60).toString().padLeft(2, '0')}', style: const TextStyle(fontSize: 10, color: Colors.white70))]), const SizedBox(height: 4), Row(children: [IconButton(iconSize: 18, padding: EdgeInsets.zero, constraints: const BoxConstraints(), onPressed: () => Process.run(_bin('adb'), ['shell', 'input', 'keyevent', '88']), icon: const Icon(Icons.skip_previous)), const SizedBox(width: 10), IconButton(iconSize: 22, padding: EdgeInsets.zero, constraints: const BoxConstraints(), onPressed: () => Process.run(_bin('adb'), ['shell', 'input', 'keyevent', '85']), icon: Icon(_mstate == 'Çalıyor' ? Icons.pause : Icons.play_arrow)), const SizedBox(width: 10), IconButton(iconSize: 18, padding: EdgeInsets.zero, constraints: const BoxConstraints(), onPressed: () => Process.run(_bin('adb'), ['shell', 'input', 'keyevent', '87']), icon: const Icon(Icons.skip_next))])]))])), padding: const EdgeInsets.all(12), alpha: 0.48))),
        if (!_drawer && !_settings && _embName == null) Positioned(left: cx(_sysPos.dx, 269), top: cy(_sysPos.dy, 95), child: GestureDetector(onPanUpdate: (d) => setState(() => _sysPos += d.delta), child: _glass(SizedBox(width: 245, child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          Row(children: [Icon(Icons.devices, size: 16, color: _acc), const SizedBox(width: 6), Expanded(child: Text(_model, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 12.5, fontWeight: FontWeight.w600, color: Colors.white))), Text(_battery >= 0 ? '%$_battery' : '-', style: TextStyle(fontSize: 12, color: _acc))]),
          const SizedBox(height: 6),
          Text('Android $_ver · Wi-Fi: ${_wifiOn ? "Açık" : "Kapalı"} · BT: ${_btOn ? "Açık" : "Kapalı"}', style: const TextStyle(fontSize: 11, color: Colors.white70)),
          const SizedBox(height: 4),
          Text('Köprü: ${_forwarded ? "Aktif" : "Kapalı (ADB yedeği)"}', style: TextStyle(fontSize: 10.5, color: _forwarded ? _acc : Colors.amberAccent)),
        ])), padding: const EdgeInsets.all(12), alpha: 0.46))),
        if (!_drawer && !_settings && _embName == null) Positioned(left: cx(_ntfPos.dx, 274), top: cy(_ntfPos.dy, 110), child: GestureDetector(onPanUpdate: (d) => setState(() => _ntfPos += d.delta), child: _glass(SizedBox(width: 250, child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          Row(children: [Icon(Icons.notifications_active, size: 16, color: _acc), const SizedBox(width: 6), Text('Bildirimler (${_notifs.length})', style: const TextStyle(fontSize: 12.5, fontWeight: FontWeight.w600, color: Colors.white))]),
          const SizedBox(height: 6),
          if (_notifs.isEmpty) const Text('Yeni bildirim yok', style: TextStyle(fontSize: 11, color: Colors.white60))
          else ..._notifs.take(3).map((n) => Padding(padding: const EdgeInsets.only(bottom: 4), child: Text('• $n', maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 11, color: Colors.white)))),
        ])), padding: const EdgeInsets.all(12), alpha: 0.46))),
        Positioned.fill(child: IgnorePointer(ignoring: !_splash, child: AnimatedOpacity(duration: const Duration(milliseconds: 520), opacity: _splash ? 1.0 : 0.0, child: Container(color: const Color(0xFF0A0D2E), child: Center(child: Column(mainAxisSize: MainAxisSize.min, children: [ClipRRect(borderRadius: BorderRadius.circular(28), child: Image.asset('assets/branding/app_icon.png', width: 96, height: 96)), const SizedBox(height: 18), const Text('OğuzDows Dexora', style: TextStyle(fontSize: 28, fontWeight: FontWeight.w700, color: Color(0xFF00D8FF), letterSpacing: 0.6)), const SizedBox(height: 6), const Text('v1.0.0', style: TextStyle(fontSize: 13, color: Colors.white60))])))))),
        if (_toast.isNotEmpty) Positioned(top: 68, left: 0, right: 0, child: Center(child: _glass(Text(_toast, style: TextStyle(color: _acc, fontWeight: FontWeight.w600, fontSize: 13)), padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 8), radius: 99, alpha: 0.65))),
        Positioned(left: 20, right: 20, bottom: 12, child: SizedBox(height: 52, child: _glass(Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
          Row(children: [
            IconButton(tooltip: 'Ana Ekran', onPressed: () { Process.start(_bin('adb'), ['shell', 'input', 'keyevent', '3']); setState(() { _embName = null; _drawer = false; }); }, icon: const Icon(Icons.home_outlined)),
            IconButton(tooltip: 'Geri', onPressed: () => Process.start(_bin('adb'), ['shell', 'input', 'keyevent', '4']), icon: const Icon(Icons.arrow_back_ios_new, size: 17)),
            IconButton(tooltip: 'Açık Sekmeler', onPressed: () => setState(() { _recents = !_recents; _qs = false; }), icon: Icon(Icons.view_carousel_outlined, size: 19, color: _recents ? _acc : Colors.white)),
          ]),
          FilledButton.icon(style: FilledButton.styleFrom(backgroundColor: _acc, foregroundColor: Colors.black), onPressed: () => setState(() { _drawer = !_drawer; _embName = null; }), icon: Icon(_drawer ? Icons.desktop_windows : Icons.apps, size: 18), label: Text(_drawer ? 'Masaüstü' : 'Uygulamalar')),
          InkWell(borderRadius: BorderRadius.circular(12), onTap: () => setState(() { _qs = !_qs; _recents = false; }), child: Padding(padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 4), child: Row(children: [
            Icon(Icons.wifi, size: 15, color: _wifiOn ? _acc : Colors.white54), const SizedBox(width: 6),
            Icon(Icons.bluetooth, size: 15, color: _btOn ? _acc : Colors.white54), const SizedBox(width: 8),
            Text('${_battery >= 0 ? '%$_battery · ' : ''}${DateTime.now().hour.toString().padLeft(2, '0')}:${DateTime.now().minute.toString().padLeft(2, '0')}', style: const TextStyle(color: Colors.white, fontSize: 13)),
          ]))),
        ]), padding: const EdgeInsets.symmetric(horizontal: 12), radius: 18, alpha: 0.48))),
      ])),
    ));
  }
}
