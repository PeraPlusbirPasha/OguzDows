import 'dart:ffi';
import 'dart:io';
import 'package:flutter/material.dart';

typedef _FindWinW = IntPtr Function(Pointer<Uint16>, Pointer<Uint16>);
typedef _FindWinWDart = int Function(Pointer<Uint16>, Pointer<Uint16>);
typedef _SetLongN = IntPtr Function(IntPtr, Int32, IntPtr);
typedef _SetLongD = int Function(int, int, int);
typedef _SetPosN = Int32 Function(IntPtr, IntPtr, Int32, Int32, Int32, Int32, Uint32);
typedef _SetPosD = int Function(int, int, int, int, int, int, int);
typedef _LocalAllocN = Pointer<Uint16> Function(Uint32, IntPtr);
typedef _LocalAllocD = Pointer<Uint16> Function(int, int);

final _k32 = Platform.isWindows ? DynamicLibrary.open('kernel32.dll') : null;
final _u32 = Platform.isWindows ? DynamicLibrary.open('user32.dll') : null;
final _alloc = _k32?.lookupFunction<_LocalAllocN, _LocalAllocD>('LocalAlloc');

Pointer<Uint16> _u16(String s) {
  final u = s.codeUnits;
  final p = _alloc!(0x0040, (u.length + 1) * 2);
  for (var i = 0; i < u.length; i++) { p[i] = u[i]; }
  p[u.length] = 0;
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
  bool _alive = true;
  String _status = '60 FPS açılıyor…';
  final _key = GlobalKey();
  static const _winTitle = 'DEXORA_EMBED_SURFACE';

  @override void initState() { super.initState(); _startWin(); }

  Future<void> _startWin() async {
    final args = ['--window-title=$_winTitle', '--window-borderless', '--always-on-top', '--stay-awake', '--max-fps=60', '--video-bit-rate=8M'];
    if (!widget.allowAudio) args.add('--no-audio');
    _proc = await Process.start(widget.scrcpyPath, args);
    if (!Platform.isWindows) { if (mounted) setState(() => _status = 'Canlı · 60 FPS'); return; }
    final findW = _u32!.lookupFunction<_FindWinW, _FindWinWDart>('FindWindowW');
    final setLong = _u32!.lookupFunction<_SetLongN, _SetLongD>('SetWindowLongPtrW');
    final parent = findW(Pointer.fromAddress(0), _u16('oguzdows_dexora'));
    for (var i = 0; i < 45 && _alive; i++) {
      await Future.delayed(const Duration(milliseconds: 120));
      _childHwnd = findW(Pointer.fromAddress(0), _u16(_winTitle));
      if (_childHwnd != 0) {
        if (parent != 0) setLong(_childHwnd, -8, parent); // GWLP_HWNDPARENT (owned, no taskbar icon)
        setLong(_childHwnd, -20, 0x00000080); // WS_EX_TOOLWINDOW (hide from taskbar/alt-tab)
        _place();
        if (mounted) setState(() => _status = 'Canlı · 60 FPS');
        return;
      }
    }
    if (mounted) setState(() => _status = 'Pencere bulunamadı');
  }

  void _place() {
    if (!Platform.isWindows || _childHwnd == 0) return;
    final rb = _key.currentContext?.findRenderObject() as RenderBox?;
    if (rb == null || !rb.hasSize) return;
    final findW = _u32!.lookupFunction<_FindWinW, _FindWinWDart>('FindWindowW');
    final setPos = _u32!.lookupFunction<_SetPosN, _SetPosD>('SetWindowPos');
    final parent = findW(Pointer.fromAddress(0), _u16('oguzdows_dexora'));
    if (parent == 0) return;
    final pRect = _alloc!(0x0040, 16).cast<Int32>();
    _u32!.lookupFunction<Int32 Function(IntPtr, Pointer<Int32>), int Function(int, Pointer<Int32>)>('GetWindowRect')(parent, pRect);
    final pos = rb.localToGlobal(Offset.zero);
    final dpr = MediaQuery.of(context).devicePixelRatio;
    final x = pRect[0] + (pos.dx * dpr).round();
    final y = pRect[1] + (pos.dy * dpr).round() + (30 * dpr).round();
    final w = (rb.size.width * dpr).round();
    final h = (rb.size.height * dpr).round();
    setPos(_childHwnd, -1, x, y, w, h, 0x0040); // HWND_TOPMOST | SWP_SHOWWINDOW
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
            Container(height: 34, padding: const EdgeInsets.symmetric(horizontal: 10), decoration: const BoxDecoration(color: Color(0xE60D1242), borderRadius: BorderRadius.vertical(top: Radius.circular(17))),
              child: Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
                Expanded(child: Text('${widget.title} · $_status', overflow: TextOverflow.ellipsis, style: const TextStyle(color: Colors.white, fontSize: 12))),
                IconButton(icon: const Icon(Icons.close, size: 15, color: Colors.white), padding: EdgeInsets.zero, onPressed: widget.onClose),
              ])),
            Expanded(child: Container(key: _key, color: Colors.black)),
          ]),
        ),
      ),
    );
  }
}
