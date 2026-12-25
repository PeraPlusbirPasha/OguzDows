import 'dart:io';
import 'dart:typed_data';
import 'package:flutter/material.dart';

class EmbeddedAndroidScreen extends StatefulWidget {
  final String adbPath, scrcpyPath, serverJar, title;
  final bool allowAudio;
  final VoidCallback onClose;
  const EmbeddedAndroidScreen({super.key, required this.adbPath, required this.scrcpyPath, required this.serverJar, required this.title, required this.allowAudio, required this.onClose});
  @override State<EmbeddedAndroidScreen> createState() => _EmbeddedAndroidScreenState();
}

class _EmbeddedAndroidScreenState extends State<EmbeddedAndroidScreen> {
  Uint8List? _frame;
  String _status = 'Görüntü alınıyor…';
  bool _alive = true;
  int _dw = 1080, _dh = 1920, _fpsCount = 0;
  DateTime _fpsMark = DateTime.now();
  Offset? _dragStart;

  @override void initState() { super.initState(); _loop(); }
  @override void dispose() { _alive = false; super.dispose(); }

  Future<void> _loop() async {
    final sz = await Process.run(widget.adbPath, ['shell', 'wm', 'size']);
    final m = RegExp(r'(\d+)x(\d+)').firstMatch(sz.stdout.toString());
    if (m != null) { _dw = int.parse(m.group(1)!); _dh = int.parse(m.group(2)!); }
    while (_alive) {
      try {
        final r = await Process.run(widget.adbPath, ['exec-out', 'screencap', '-p'], stdoutEncoding: null);
        final out = r.stdout;
        if (out is List<int> && out.length > 8 && out[0] == 137 && out[1] == 80 && out[2] == 78 && out[3] == 71) {
          _fpsCount++;
          final now = DateTime.now();
          if (now.difference(_fpsMark).inMilliseconds >= 1000) {
            final fps = _fpsCount; _fpsCount = 0; _fpsMark = now;
            if (mounted) setState(() { _frame = Uint8List.fromList(out); _status = 'Canlı · $fps FPS'; });
          } else if (mounted) {
            setState(() { _frame = Uint8List.fromList(out); if (_status.startsWith('Görüntü')) _status = 'Canlı'; });
          }
        }
      } catch (e) { if (mounted) setState(() => _status = 'Hata: $e'); }
      await Future.delayed(const Duration(milliseconds: 60));
    }
  }

  void _tap(Offset p, BoxConstraints b) {
    final x = (p.dx / b.maxWidth * _dw).round().clamp(0, _dw);
    final y = (p.dy / b.maxHeight * _dh).round().clamp(0, _dh);
    Process.run(widget.adbPath, ['shell', 'input', 'tap', '$x', '$y']);
  }

  void _swipe(Offset a, Offset z, BoxConstraints b) {
    final x1 = (a.dx / b.maxWidth * _dw).round().clamp(0, _dw);
    final y1 = (a.dy / b.maxHeight * _dh).round().clamp(0, _dh);
    final x2 = (z.dx / b.maxWidth * _dw).round().clamp(0, _dw);
    final y2 = (z.dy / b.maxHeight * _dh).round().clamp(0, _dh);
    Process.run(widget.adbPath, ['shell', 'input', 'swipe', '$x1', '$y1', '$x2', '$y2', '180']);
  }

  @override Widget build(BuildContext context) => Container(
    decoration: BoxDecoration(color: Colors.black, borderRadius: BorderRadius.circular(18), border: Border.all(color: Colors.white24)),
    child: Column(children: [
      Container(height: 36, padding: const EdgeInsets.symmetric(horizontal: 12), decoration: const BoxDecoration(color: Color(0xCC0D1242), borderRadius: BorderRadius.vertical(top: Radius.circular(17))),
        child: Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
          Expanded(child: Text('${widget.title} · $_status', overflow: TextOverflow.ellipsis, style: const TextStyle(color: Colors.white, fontSize: 12.5))),
          IconButton(icon: const Icon(Icons.close, size: 16, color: Colors.white), padding: EdgeInsets.zero, onPressed: widget.onClose),
        ])),
      Expanded(child: Center(child: _frame == null
          ? const CircularProgressIndicator(color: Color(0xFF00D8FF))
          : AspectRatio(
              aspectRatio: _dw / _dh,
              child: LayoutBuilder(builder: (_, box) => GestureDetector(
                onTapUp: (d) => _tap(d.localPosition, box),
                onPanStart: (d) => _dragStart = d.localPosition,
                onPanEnd: (d) { if (_dragStart != null) _swipe(_dragStart!, d.localPosition, box); _dragStart = null; },
                child: Image.memory(_frame!, fit: BoxFit.contain, gaplessPlayback: true),
              )),
            ))),
    ]),
  );
}
