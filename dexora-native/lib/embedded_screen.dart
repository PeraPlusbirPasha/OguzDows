import 'dart:io';
import 'package:flutter/material.dart';

class EmbeddedAndroidScreen extends StatefulWidget {
  final String adbPath, scrcpyPath, serverJar, title, pkg;
  final bool allowAudio, multiWindow;
  final VoidCallback onClose;
  const EmbeddedAndroidScreen({super.key, required this.adbPath, required this.scrcpyPath, required this.serverJar, required this.title, this.pkg = '', required this.allowAudio, this.multiWindow = false, required this.onClose});
  @override State<EmbeddedAndroidScreen> createState() => _EmbeddedAndroidScreenState();
}

class _EmbeddedAndroidScreenState extends State<EmbeddedAndroidScreen> {
  Process? _proc;
  String _status = '60 FPS pencere açıldı';

  @override void initState() { super.initState(); _launch(); }

  Future<void> _launch() async {
    try {
      final args = [
        '--window-title=${widget.title} · Dexora',
        '--always-on-top', '--stay-awake',
        Platform.isLinux ? '--window-height=620' : '--window-height=760', '--max-fps=60', '--video-bit-rate=8M',
      ];
      if (!widget.allowAudio) args.add('--no-audio');
      if (widget.multiWindow && widget.pkg.isNotEmpty) { args.add('--new-display=720x1280'); args.add('--start-app=${widget.pkg}'); }
      _proc = await Process.start(widget.scrcpyPath, args);
      _proc!.exitCode.then((_) { if (mounted) widget.onClose(); });
    } catch (e) {
      if (mounted) setState(() => _status = 'Hata: $e');
    }
  }

  @override void dispose() { _proc?.kill(); super.dispose(); }

  @override Widget build(BuildContext context) => Center(
    child: Container(
      padding: const EdgeInsets.symmetric(horizontal: 24, vertical: 18),
      decoration: BoxDecoration(color: Colors.black.withOpacity(0.55), borderRadius: BorderRadius.circular(20), border: Border.all(color: Colors.white24)),
      child: Row(mainAxisSize: MainAxisSize.min, children: [
        const Icon(Icons.cast_connected, color: Colors.white, size: 22),
        const SizedBox(width: 12),
        Text('${widget.title} · $_status', style: const TextStyle(color: Colors.white, fontSize: 13.5)),
        const SizedBox(width: 16),
        FilledButton.tonalIcon(onPressed: widget.onClose, icon: const Icon(Icons.close, size: 16), label: const Text('Kapat')),
      ]),
    ),
  );
}
