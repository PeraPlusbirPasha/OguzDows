import 'dart:convert';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:media_kit/media_kit.dart';
import 'package:media_kit_video/media_kit_video.dart';

class EmbeddedAndroidScreen extends StatefulWidget {
  final String adbPath;
  final String scrcpyPath;
  final String serverJar;
  final String title;
  final bool allowAudio;
  final VoidCallback onClose;

  const EmbeddedAndroidScreen({
    super.key,
    required this.adbPath,
    required this.scrcpyPath,
    required this.serverJar,
    required this.title,
    required this.allowAudio,
    required this.onClose,
  });

  @override
  State<EmbeddedAndroidScreen> createState() => _EmbeddedAndroidScreenState();
}

class _EmbeddedAndroidScreenState extends State<EmbeddedAndroidScreen> {
  late final Player _player = Player();
  late final VideoController _ctrl = VideoController(_player);
  Process? _srv;
  String _status = 'Başlatılıyor…';
  int _dw = 1080, _dh = 1920;

  @override
  void initState() { super.initState(); _boot(); }

  Future<String> _detectVer() async {
    try {
      final r = await Process.run(widget.scrcpyPath, ['--version']);
      final m = RegExp(r'scrcpy\s+([0-9]+\.[0-9]+(?:\.[0-9]+)?)').firstMatch(r.stdout.toString());
      if (m != null) return m.group(1)!;
    } catch (_) {}
    return '3.1';
  }

  Future<void> _boot() async {
    try {
      final sz = await Process.run(widget.adbPath, ['shell', 'wm', 'size']);
      final m = RegExp(r'(\d+)x(\d+)').firstMatch(sz.stdout.toString());
      if (m != null) { _dw = int.parse(m.group(1)!); _dh = int.parse(m.group(2)!); }
      final ver = await _detectVer();
      await Process.run(widget.adbPath, ['push', widget.serverJar, '/data/local/tmp/scrcpy-server.jar']);
      await Process.run(widget.adbPath, ['forward', 'tcp:27183', 'localabstract:scrcpy']);
      final audio = widget.allowAudio ? 'true' : 'false';
      _srv = await Process.start(widget.adbPath, [
        'shell', 'CLASSPATH=/data/local/tmp/scrcpy-server.jar',
        'app_process', '/', 'com.genymobile.scrcpy.Server', ver,
        'tunnel_forward=true', 'control=false', 'audio=$audio',
        'video_codec=h264', 'video_bit_rate=4000000', 'max_size=1280', 'max_fps=30',
        'send_dummy_byte=false', 'send_device_meta=false', 'send_frame_meta=false',
        'raw_stream=true', 'cleanup=true',
      ]);
      _srv!.stderr.transform(utf8.decoder).listen((err) {
        if (err.trim().isNotEmpty && mounted) setState(() => _status = err.trim().split('\n').last);
      });
      await Future.delayed(const Duration(milliseconds: 1100));
      await _player.open(Media('tcp://127.0.0.1:27183'));
      if (mounted) setState(() => _status = 'Canlı (scrcpy $ver)');
    } catch (e) {
      if (mounted) setState(() => _status = 'Hata: $e');
    }
  }

  @override
  void dispose() { _player.dispose(); _srv?.kill(); super.dispose(); }

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: BoxDecoration(color: Colors.black, borderRadius: BorderRadius.circular(18), border: Border.all(color: const Color(0xFF00D8FF).withOpacity(0.45))),
      child: Column(children: [
        Container(
          height: 36, padding: const EdgeInsets.symmetric(horizontal: 12),
          decoration: const BoxDecoration(color: Color(0xFF10124F), borderRadius: BorderRadius.vertical(top: Radius.circular(17))),
          child: Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
            Expanded(child: Text('${widget.title} · $_status', overflow: TextOverflow.ellipsis, style: const TextStyle(color: Colors.white, fontSize: 12.5))),
            IconButton(icon: const Icon(Icons.close, size: 16, color: Colors.white), padding: EdgeInsets.zero, onPressed: widget.onClose),
          ]),
        ),
        Expanded(child: LayoutBuilder(builder: (_, box) => GestureDetector(
          onTapDown: (d) {
            final x = (d.localPosition.dx / box.maxWidth * _dw).round();
            final y = (d.localPosition.dy / box.maxHeight * _dh).round();
            Process.run(widget.adbPath, ['shell', 'input', 'tap', '$x', '$y']);
          },
          child: Video(controller: _ctrl, controls: NoVideoControls),
        ))),
      ]),
    );
  }
}
