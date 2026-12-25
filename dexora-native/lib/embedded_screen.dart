import 'dart:ffi';
import 'dart:io';
import 'dart:typed_data';
import 'package:flutter/material.dart';

typedef _FindWinW = IntPtr Function(Pointer<Uint16>, Pointer<Uint16>);
typedef _FindWinWDart = int Function(Pointer<Uint16>, Pointer<Uint16>);
typedef _SetParentN = IntPtr Function(IntPtr, IntPtr);
typedef _SetParentD = int Function(int, int);
typedef _SetStyleN = IntPtr Function(IntPtr, Int32, IntPtr);
typedef _SetStyleD = int Function(int, int, int);
typedef _MoveWinN = Int32 Function(IntPtr, Int32, Int32, Int32, Int32, Int32);
typedef _MoveWinD = int Function(int, int, int, int, int, int);

Pointer<Uint16> _u16(String s) {
  final units = s.codeUnits;
  final buf = List<int>.filled(units.length + 1, 0);
  for (var i = 0; i < units.length; i++) { buf[i] = units[i]; }
  return _allocU16(buf);
}

// Allocate via kernel32 LocalAlloc (zero extra packages needed)
typedef _LocalAllocN = Pointer<Uint16> Function(Uint32, IntPtr);
typedef _LocalAllocD = Pointer<Uint16> Function(int, int);
final _k32 = Platform.isWindows ? DynamicLibrary.open('kernel32.dll') : null;
final _u32 = Platform.isWindows ? DynamicLibrary.open('user32.dll') : null;
final _localAlloc = _k32?.lookupFunction<_LocalAllocN, _LocalAllocD>('LocalAlloc');
Pointer<Uint16> _allocU16(List<int> units) {
  final p = _localAlloc!(0x0040, units.length * 2);
  for (var i = 0; i < units.length; i++) { p[i] = units[i]; }
  return p;
}

class EmbeddedAndroidScreen extends StatefulWidget {
  final String adbPath, scrcpyPath, serverJar, title;
  final bool allowAudio;
  final VoidCallback onClose;
  const EmbeddedAndroidScreen({super.key, required this.adbPath, required this.scrcpyPath, required this.serverJar, required this.title, required this.allowAudio, required this.onClose});
  @override State<EmbeddedAndroidScreen> createState() => _EmbeddedAndroidScreenState();
}

class _EmbeddedAndroidScreenState extends State<EmbeddedAndroidScreen> {
  Process? _proc;
  int _childHwnd = 0;
  Uint8List? _frame;
  bool _alive = true;
  String _status = '60 FPS bağlanıyor…';
  final _key = GlobalKey();
  static const _winTitle = 'DEXORA_EMBED_SURFACE';

  @override void initState() { super.initState(); Platform.isWindows ? _startWinEmbed() : _startLinuxLoop(); }

  Future<void> _startWinEmbed() async {
    final args = ['--window-title=$_winTitle', '--window-borderless', '--stay-awake', '--max-fps=60', '--video-bit-rate=8M'];
    if (!widget.allowAudio) args.add('--no-audio');
    _proc = await Process.start(widget.scrcpyPath, args);
    final findW = _u32!.lookupFunction<_FindWinW, _FindWinWDart>('FindWindowW');
    final setParent = _u32!.lookupFunction<_SetParentN, _SetParentD>('SetParent');
    final setStyle = _u32!.lookupFunction<_SetStyleN, _SetStyleD>('SetWindowLongPtrW');
    final parentHwnd = findW(Pointer.fromAddress(0), _u16('oguzdows_dexora'));
    for (var i = 0; i < 40 && _alive; i++) {
      await Future.delayed(const Duration(milliseconds: 120));
      _childHwnd = findW(Pointer.fromAddress(0), _u16(_winTitle));
      if (_childHwnd != 0 && parentHwnd != 0) {
        setStyle(_childHwnd, -16, 0x40000000 | 0x10000000); // WS_CHILD | WS_VISIBLE
        setParent(_childHwnd, parentHwnd);
        _place();
        if (mounted) setState(() => _status = 'Canlı · 60 FPS');
        return;
      }
    }
    if (mounted) setState(() => _status = 'Pencere yakalanamadı');
  }

  void _place() {
    if (!Platform.isWindows || _childHwnd == 0) return;
    final rb = _key.currentContext?.findRenderObject() as RenderBox?;
    if (rb == null || !rb.hasSize) return;
    final pos = rb.localToGlobal(Offset.zero);
    final move = _u32!.lookupFunction<_MoveWinN, _MoveWinD>('MoveWindow');
    final dpr = MediaQuery.of(context).devicePixelRatio;
    move(_childHwnd, (pos.dx * dpr).round(), (pos.dy * dpr).round(), (rb.size.width * dpr).round(), (rb.size.height * dpr).round(), 1);
  }

  Future<void> _startLinuxLoop() async {
    while (_alive) {
      try {
        final r = await Process.run(widget.adbPath, ['exec-out', 'screencap', '-p'], stdoutEncoding: null);
        final out = r.stdout;
        if (out is List<int> && out.length > 8 && out[0] == 137) {
          if (mounted) setState(() { _frame = Uint8List.fromList(out); _status = 'Canlı'; });
        }
      } catch (_) {}
      await Future.delayed(const Duration(milliseconds: 80));
    }
  }

  @override void dispose() { _alive = false; _proc?.kill(); super.dispose(); }

  @override Widget build(BuildContext context) {
    WidgetsBinding.instance.addPostFrameCallback((_) => _place());
    return Center(
      child: AspectRatio(
        aspectRatio: 9 / 16,
        child: Container(
          decoration: BoxDecoration(color: Colors.black, borderRadius: BorderRadius.circular(18), border: Border.all(color: const Color(0xFF00D8FF).withOpacity(0.5))),
          child: Column(children: [
            Container(
              height: 34, padding: const EdgeInsets.symmetric(horizontal: 10),
              decoration: const BoxDecoration(color: Color(0xE60D1242), borderRadius: BorderRadius.vertical(top: Radius.circular(17))),
              child: Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
                Expanded(child: Text('${widget.title} · $_status', overflow: TextOverflow.ellipsis, style: const TextStyle(color: Colors.white, fontSize: 12))),
                IconButton(icon: const Icon(Icons.close, size: 15, color: Colors.white), padding: EdgeInsets.zero, onPressed: widget.onClose),
              ]),
            ),
            Expanded(child: Container(key: _key, color: Colors.black, child: Platform.isWindows ? null : (_frame == null ? const Center(child: CircularProgressIndicator()) : Image.memory(_frame!, fit: BoxFit.contain, gaplessPlayback: true)))),
          ]),
        ),
      ),
    );
  }
}
