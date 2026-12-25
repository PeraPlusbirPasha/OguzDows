import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:ui';
import 'package:flutter/material.dart';
import 'package:http/http.dart' as http;
import 'embedded_screen.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  runApp(const DexoraApp());
}

class DexoraApp extends StatelessWidget {
  const DexoraApp({super.key});
  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'OğuzDows Dexora',
      debugShowCheckedModeBanner: false,
      theme: ThemeData.dark(useMaterial3: true).copyWith(
        scaffoldBackgroundColor: const Color(0xFF0A0D32),
        colorScheme: ColorScheme.fromSeed(
          seedColor: const Color(0xFF00D8FF),
          brightness: Brightness.dark,
        ),
      ),
      home: const DexoraHome(),
    );
  }
}

class DexoraHome extends StatefulWidget {
  const DexoraHome({super.key});
  @override
  State<DexoraHome> createState() => _DexoraHomeState();
}

class _DexoraHomeState extends State<DexoraHome> {
  static const _bridge = 'http://127.0.0.1:47556';
  List<Map<String, dynamic>> _apps = [];
  String _model = 'Cihaz bekleniyor', _ver = '-', _query = '';
  int _battery = -1;
  bool _forwarded = false, _drawer = false;
  String? _embName;
  bool _qs = false, _settings = false, _recents = false, _wifiOn = true, _btOn = false;
  double _bright = 128;
  List<String> _notifs = [];
  final List<Map<String, String>> _tabs = [];
  int _wp = 0;
  static const _wps = ['assets/wallpapers/anadolu-gecesi.jpg','assets/wallpapers/oludeniz-kiyisi.jpg','assets/wallpapers/pamukkale-teraslari.jpg','assets/wallpapers/tuz-golu-aksami.jpg','assets/wallpapers/vapur.jpg','assets/wallpapers/horon.jpg','assets/wallpapers/halay.jpg','assets/wallpapers/kilim.jpg'];
  Timer? _timer;

  String _bin(String name) {
    final exe = Platform.isWindows ? '$name.exe' : name;
    final bundled = '${File(Platform.resolvedExecutable).parent.path}${Platform.pathSeparator}engine${Platform.pathSeparator}$exe';
    return File(bundled).existsSync() ? bundled : exe;
  }

  @override
  void initState() {
    super.initState();
    _sync();
    _timer = Timer.periodic(const Duration(seconds: 4), (_) => _sync());
  }

  @override
  void dispose() { _timer?.cancel(); super.dispose(); }

  Future<void> _sync() async {
    try {
      if (!_forwarded) {
        await Process.run(_bin('adb'), ['forward', 'tcp:47556', 'tcp:47556']);
        _forwarded = true;
      }
      final infoRes = await http.get(Uri.parse('$_bridge/info')).timeout(const Duration(seconds: 2));
      if (infoRes.statusCode == 200) {
        final d = jsonDecode(infoRes.body) as Map<String, dynamic>;
        setState(() {
          _model = '${d['manufacturer'] ?? ''} ${d['model'] ?? 'Android'}'.trim();
          _ver = '${d['android'] ?? '-'}';
          _battery = (d['battery'] ?? -1) as int;
        });
      }
      final wOut = await Process.run(_bin('adb'), ['shell','settings','get','global','wifi_on']);
      final bOut = await Process.run(_bin('adb'), ['shell','settings','get','global','bluetooth_on']);
      final brOut = await Process.run(_bin('adb'), ['shell','settings','get','system','screen_brightness']);
      final nOut = await Process.run(_bin('adb'), ['shell','dumpsys','notification','--noredact']);
      final ns = RegExp(r'android\.title=(?:String )?\(([^)]+)\)').allMatches(nOut.stdout.toString()).map((m) => m.group(1)!.trim()).where((x) => x.isNotEmpty).toSet().take(4).toList();
      if (mounted) setState(() { _wifiOn = wOut.stdout.toString().trim() != '0'; _btOn = bOut.stdout.toString().trim() != '0'; _bright = (double.tryParse(brOut.stdout.toString().trim()) ?? _bright).clamp(1, 255); _notifs = ns; });
      final appsRes = await http.get(Uri.parse('$_bridge/apps')).timeout(const Duration(seconds: 3));
      if (appsRes.statusCode == 200) {
        final list = (jsonDecode(appsRes.body)['apps'] as List).cast<Map<String, dynamic>>();
        setState(() => _apps = list);
      }
    } catch (_) { _forwarded = false; }
  }

  Future<void> _openApp(String pkg, String name) async {
    if (pkg.isNotEmpty) { try { await http.get(Uri.parse('$_bridge/launch?pkg=${Uri.encodeComponent(pkg)}')); } catch (_) {} }
    final args = ['--window-title=$name', '--stay-awake'];
    final major = int.tryParse(_ver.split('.').first) ?? 0;
    if (major >= 11) { args.addAll(['--audio-source=output', '--audio-codec=opus']); } else { args.add('--no-audio'); }
    setState(() { if (pkg.isNotEmpty && !_tabs.any((t) => t['pkg'] == pkg)) _tabs.add({'pkg': pkg, 'name': name}); _embName = name.isEmpty ? 'Ekran' : name; _drawer = false; _recents = false; });
  }

  @override
  Widget build(BuildContext context) {
    final filtered = _apps.where((a) => _query.isEmpty || (a['name'] ?? '').toString().toLowerCase().contains(_query.toLowerCase())).toList();
    return Scaffold(
      body: Container(
        decoration: BoxDecoration(
          image: DecorationImage(image: AssetImage(_wps[_wp]), fit: BoxFit.cover),
        ),
        child: SafeArea(
          child: Padding(
            padding: const EdgeInsets.all(20),
            child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
                Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                  const Text('OğuzDows Dexora', style: TextStyle(fontSize: 22, fontWeight: FontWeight.w700, color: Color(0xFF00D8FF))),
                  const SizedBox.shrink(),
                ]),
                FilledButton.icon(onPressed: _sync, icon: const Icon(Icons.refresh, size: 18), label: const Text('Yenile')),
              ]),
              const SizedBox(height: 16),
              TextField(
                onChanged: (v) => setState(() { _query = v; if (v.isNotEmpty) _drawer = true; }),
                decoration: InputDecoration(
                  hintText: 'Uygulama ara', prefixIcon: const Icon(Icons.search),
                  filled: true, fillColor: Colors.black.withOpacity(0.38),
                  border: OutlineInputBorder(borderRadius: BorderRadius.circular(18), borderSide: BorderSide.none),
                ),
              ),
              const SizedBox(height: 16),
              Expanded(
                child: _embName != null
                    ? EmbeddedAndroidScreen(
                        adbPath: _bin('adb'),
                        scrcpyPath: _bin('scrcpy'),
                        serverJar: '${File(Platform.resolvedExecutable).parent.path}${Platform.pathSeparator}engine${Platform.pathSeparator}scrcpy-server',
                        title: _embName!,
                        allowAudio: (int.tryParse(_ver.split('.').first) ?? 0) >= 11,
                        onClose: () => setState(() => _embName = null),
                      )
                    : !_drawer ? Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
                  SizedBox(width: 220, child: Wrap(spacing: 12, runSpacing: 16, children: _apps.take(8).map((a) {
                    final pk = a['pkg'].toString(); final nm = a['name'].toString();
                    return SizedBox(width: 96, child: InkWell(borderRadius: BorderRadius.circular(14), onTap: () => _openApp(pk, nm), child: Padding(padding: const EdgeInsets.all(6), child: Column(mainAxisSize: MainAxisSize.min, children: [
                      ClipRRect(borderRadius: BorderRadius.circular(14), child: Image.network('$_bridge/icon?pkg=${Uri.encodeComponent(pk)}', width: 48, height: 48, fit: BoxFit.cover, errorBuilder: (_, __, ___) => const Icon(Icons.apps, size: 48, color: Color(0xFF00D8FF)))),
                      const SizedBox(height: 4), Text(nm, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 11.5, color: Colors.white, shadows: [Shadow(color: Colors.black87, blurRadius: 5)])),
                    ]))));
                  }).toList())),
                  const Spacer(),
                  Container(width: 270, padding: const EdgeInsets.all(20), decoration: BoxDecoration(color: Colors.black.withOpacity(0.36), borderRadius: BorderRadius.circular(22), border: Border.all(color: Colors.white24)), child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
                    Text('${DateTime.now().hour.toString().padLeft(2,'0')}:${DateTime.now().minute.toString().padLeft(2,'0')}', style: const TextStyle(fontSize: 48, fontWeight: FontWeight.w200, color: Colors.white)),
                    Text(_apps.isEmpty ? 'Bağlantı bekleniyor' : '${_apps.length} uygulama hazır', style: const TextStyle(fontSize: 13, color: Colors.white70)),
                    const SizedBox(height: 14),
                    Row(children: [
                      FilledButton.icon(onPressed: () => _openApp('', _model), icon: const Icon(Icons.cast, size: 17), label: const Text('Canlı Ekran')),
                    ]),
                  ])),
                ]) : filtered.isEmpty
                    ? const Center(child: Text('Telefonu USB ile bağlayıp OğuzDows Launcher’ı açın', style: TextStyle(color: Colors.white60)))
                    : GridView.builder(
                        gridDelegate: const SliverGridDelegateWithMaxCrossAxisExtent(maxCrossAxisExtent: 112, mainAxisSpacing: 12, crossAxisSpacing: 12, childAspectRatio: 0.88),
                        itemCount: filtered.length,
                        itemBuilder: (_, i) {
                          final a = filtered[i];
                          final pkg = a['pkg'].toString();
                          final name = a['name'].toString();
                          return InkWell(
                            borderRadius: BorderRadius.circular(14),
                            onTap: () => _openApp(pkg, name),
                            child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                              ClipRRect(
                                borderRadius: BorderRadius.circular(14),
                                child: Image.network('$_bridge/icon?pkg=${Uri.encodeComponent(pkg)}', width: 52, height: 52, fit: BoxFit.cover,
                                    errorBuilder: (_, __, ___) => const SizedBox(width: 52, height: 52, child: Icon(Icons.apps, color: Color(0xFF00D8FF)))),
                              ),
                              const SizedBox(height: 6),
                              Text(name, maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 12, color: Colors.white)),
                            ]),
                          );
                        },
                      ),
              ),
              if (_recents) Align(alignment: Alignment.centerLeft, child: ClipRRect(borderRadius: BorderRadius.circular(18), child: BackdropFilter(filter: ImageFilter.blur(sigmaX: 18, sigmaY: 18), child: Container(margin: const EdgeInsets.only(top: 8), padding: const EdgeInsets.all(12), decoration: BoxDecoration(color: Colors.white.withOpacity(0.14), borderRadius: BorderRadius.circular(18), border: Border.all(color: Colors.white30)), child: _tabs.isEmpty ? const Text('Açık sekme yok', style: TextStyle(color: Colors.white70, fontSize: 12.5)) : Wrap(spacing: 8, runSpacing: 8, children: _tabs.map((t) => InputChip(avatar: Image.network('$_bridge/icon?pkg=${Uri.encodeComponent(t['pkg']!)}', width: 18, height: 18, errorBuilder: (_, __, ___) => const Icon(Icons.apps, size: 16)), label: Text(t['name']!), onPressed: () => _openApp(t['pkg']!, t['name']!), onDeleted: () { Process.run(_bin('adb'), ['shell', 'am', 'force-stop', t['pkg']!]); setState(() { _tabs.remove(t); if (_embName == t['name']) _embName = null; }); })).toList()))))),
              if (_settings) Align(alignment: Alignment.center, child: ClipRRect(borderRadius: BorderRadius.circular(22), child: BackdropFilter(filter: ImageFilter.blur(sigmaX: 20, sigmaY: 20), child: Container(width: 420, padding: const EdgeInsets.all(20), decoration: BoxDecoration(color: Colors.black.withOpacity(0.55), borderRadius: BorderRadius.circular(22), border: Border.all(color: Colors.white30)), child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [const Text('OğuzDows Dexora Ayarları', style: TextStyle(fontSize: 16, fontWeight: FontWeight.w600, color: Color(0xFF00D8FF))), IconButton(icon: const Icon(Icons.close, size: 18, color: Colors.white), onPressed: () => setState(() => _settings = false))]), Text('Cihaz: $_model · Android $_ver · Pil %$_battery', style: const TextStyle(fontSize: 12.5, color: Colors.white70)), const SizedBox(height: 12), const Text('OğuzDows Duvar Kağıtları', style: TextStyle(fontSize: 12, color: Colors.white70)), const SizedBox(height: 8), Wrap(spacing: 8, runSpacing: 8, children: List.generate(_wps.length, (i) => GestureDetector(onTap: () => setState(() => _wp = i), child: Container(width: 78, height: 44, decoration: BoxDecoration(image: DecorationImage(image: AssetImage(_wps[i]), fit: BoxFit.cover), borderRadius: BorderRadius.circular(10), border: Border.all(color: _wp == i ? const Color(0xFF00D8FF) : Colors.white38, width: _wp == i ? 2 : 1)))))), ]))))),
              if (_qs) Align(alignment: Alignment.centerRight, child: ClipRRect(borderRadius: BorderRadius.circular(20), child: BackdropFilter(filter: ImageFilter.blur(sigmaX: 18, sigmaY: 18), child: Container(width: 300, margin: const EdgeInsets.only(top: 8), padding: const EdgeInsets.all(14), decoration: BoxDecoration(color: Colors.white.withOpacity(0.14), borderRadius: BorderRadius.circular(20), border: Border.all(color: Colors.white30)), child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [Wrap(spacing: 8, runSpacing: 8, children: [FilterChip(selected: _wifiOn, label: const Text('Wi-Fi'), onSelected: (v) { setState(() => _wifiOn = v); Process.start(_bin('adb'), ['shell','svc','wifi', v ? 'enable' : 'disable']); }), FilterChip(selected: _btOn, label: const Text('Bluetooth'), onSelected: (v) { setState(() => _btOn = v); Process.start(_bin('adb'), ['shell','svc','bluetooth', v ? 'enable' : 'disable']); }), ActionChip(label: const Text('Ses +'), onPressed: () => Process.start(_bin('adb'), ['shell','input','keyevent','24'])), ActionChip(label: const Text('Ses -'), onPressed: () => Process.start(_bin('adb'), ['shell','input','keyevent','25'])), ActionChip(label: const Text('Dexora Ayarlar'), onPressed: () => setState(() { _settings = true; _qs = false; }))]),const SizedBox(height: 10), Slider(value: _bright, min: 1, max: 255, activeColor: const Color(0xFF00D8FF), onChanged: (v) { setState(() => _bright = v); Process.run(_bin('adb'), ['shell','settings','put','system','screen_brightness','${v.round()}']); }),
if (_notifs.isNotEmpty) ...[const Text('Bildirimler', style: TextStyle(fontSize: 12, color: Colors.white70)), const SizedBox(height: 4), ..._notifs.map((n) => Text('• $n', maxLines: 1, overflow: TextOverflow.ellipsis, style: const TextStyle(fontSize: 11.5, color: Colors.white)))],
const SizedBox(height: 6), const Text('OğuzDows Duvar Kağıtları', style: TextStyle(fontSize: 12, color: Colors.white70)), const SizedBox(height: 6), Wrap(spacing: 6, runSpacing: 6, children: List.generate(_wps.length, (i) => GestureDetector(onTap: () => setState(() => _wp = i), child: Container(width: 52, height: 30, decoration: BoxDecoration(image: DecorationImage(image: AssetImage(_wps[i]), fit: BoxFit.cover), borderRadius: BorderRadius.circular(8), border: Border.all(color: _wp == i ? const Color(0xFF00D8FF) : Colors.white38, width: _wp == i ? 2 : 1)))))),]))))), 
              const SizedBox(height: 12),
              Container(
                height: 52, padding: const EdgeInsets.symmetric(horizontal: 14),
                decoration: BoxDecoration(color: Colors.black.withOpacity(0.46), borderRadius: BorderRadius.circular(16), border: Border.all(color: Colors.white24)),
                child: Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
                  Row(children: [
                    IconButton(onPressed: () => Process.start(_bin('adb'), ['shell','input','keyevent','3']), icon: const Icon(Icons.home_outlined)),
                    IconButton(tooltip: 'Geri', onPressed: () => Process.start(_bin('adb'), ['shell','input','keyevent','4']), icon: const Icon(Icons.arrow_back_ios_new, size: 18)),
                    IconButton(tooltip: 'Açık Sekmeler', onPressed: () => setState(() { _recents = !_recents; _qs = false; }), icon: Icon(Icons.view_carousel_outlined, size: 19, color: _recents ? const Color(0xFF00D8FF) : Colors.white)),
                  ]),
                  FilledButton.icon(onPressed: () => setState(() => _drawer = !_drawer), icon: Icon(_drawer ? Icons.desktop_windows : Icons.apps, size: 18), label: Text(_drawer ? 'Masaüstü' : 'Uygulamalar')),
                  InkWell(borderRadius: BorderRadius.circular(12), onTap: () => setState(() => _qs = !_qs), child: Padding(padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 6), child: Row(mainAxisSize: MainAxisSize.min, children: [Icon(Icons.wifi, size: 15, color: _wifiOn ? const Color(0xFF00D8FF) : Colors.white54), const SizedBox(width: 6), Icon(Icons.bluetooth, size: 15, color: _btOn ? const Color(0xFF00D8FF) : Colors.white54), const SizedBox(width: 8), Text('${_battery >= 0 ? '🔋 %$_battery · ' : ''}${DateTime.now().hour.toString().padLeft(2,'0')}:${DateTime.now().minute.toString().padLeft(2,'0')}', style: const TextStyle(color: Colors.white))]))),
                ]),
              ),
            ]),
          ),
        ),
      ),
    );
  }
}
