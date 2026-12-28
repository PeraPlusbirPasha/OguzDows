"""Narrow, shared local-file and removable-media contracts for OğuzDows tools.

This module deliberately has no GTK, daemon, shell command or root side effect.
The package and image front ends use it for a truthful preview; their separate
Polkit helpers repeat every safety-relevant check immediately before mutating
packages or a block device.
"""
from __future__ import annotations

import json
import os
import re
import stat
import subprocess

MAX_LOCAL_FILE = 64 * 1024 * 1024 * 1024
IMAGE_SUFFIXES = ('.iso', '.img', '.raw', '.bin', '.dd')
EVENT_PREFIX = 'OGUZDOWS_LOCAL_EVENT='


class LocalToolError(ValueError):
    """A user-facing, bounded validation error."""


def human_size(value):
    try:
        value = int(value)
    except (TypeError, ValueError):
        return 'bilinmiyor'
    if value < 0:
        return 'bilinmiyor'
    units = ('B', 'KiB', 'MiB', 'GiB', 'TiB')
    amount = float(value)
    for unit in units:
        if amount < 1024 or unit == units[-1]:
            return (str(int(amount)) if unit == 'B' else f'{amount:.1f}') + ' ' + unit
        amount /= 1024
    return 'bilinmiyor'


def _absolute_path(value):
    if not isinstance(value, (str, os.PathLike)):
        raise LocalToolError('Yerel dosya yolu geçersiz.')
    path = os.fspath(value)
    if not path or '\x00' in path or len(path) > 4096 or not os.path.isabs(path):
        raise LocalToolError('Yalnız mutlak, yerel dosya yolu kullanılabilir.')
    return path


def open_regular(value, maximum=MAX_LOCAL_FILE):
    """Open one existing local regular file without following its final link.

    Callers that keep the descriptor (the privileged helpers) consume that
    descriptor directly, so replacing the pathname later cannot redirect an
    accepted image/package stream.
    """
    path = _absolute_path(value)
    try:
        descriptor = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC)
    except OSError as error:
        raise LocalToolError('Dosya güvenli biçimde açılamadı: ' + str(error)) from error
    try:
        details = os.fstat(descriptor)
        if not stat.S_ISREG(details.st_mode):
            raise LocalToolError('Yalnız normal yerel dosyalar kullanılabilir.')
        if details.st_size <= 0 or details.st_size > maximum:
            raise LocalToolError('Dosya boyutu desteklenen sınırda değil.')
        return descriptor, details
    except Exception:
        os.close(descriptor)
        raise


def regular_file(value, suffixes=None, maximum=MAX_LOCAL_FILE):
    path = _absolute_path(value)
    if suffixes and not path.lower().endswith(tuple(suffixes)):
        raise LocalToolError('Dosya türü bu araç tarafından desteklenmiyor.')
    descriptor, details = open_regular(path, maximum)
    os.close(descriptor)
    return {'path': path, 'size': details.st_size, 'size_text': human_size(details.st_size)}


def image_file(value):
    return regular_file(value, IMAGE_SUFFIXES)


def _run(command, timeout=12):
    try:
        return subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True, errors='replace', timeout=timeout,
                              check=False)
    except (OSError, subprocess.SubprocessError) as error:
        raise LocalToolError('Yerel sistem aracı çalıştırılamadı: ' + str(error)) from error


def _field(path, name, execute):
    result = execute(['/usr/bin/dpkg-deb', '--field', path, name])
    if result.returncode:
        detail = (result.stderr or result.stdout or 'denetlenemedi').strip().replace('\n', ' ')
        raise LocalToolError('.deb bilgisi okunamadı: ' + detail[:400])
    return result.stdout.strip()


def _short(value, maximum=500):
    value = ' '.join(str(value or '').replace('\x00', '').split())
    return value[:maximum]


def split_dependencies(value):
    """Split package dependency clauses without breaking version alternatives."""
    if not value:
        return []
    groups, current, depth = [], [], 0
    for character in value:
        if character in '([':
            depth += 1
        elif character in ')]' and depth:
            depth -= 1
        if character == ',' and not depth:
            item = ''.join(current).strip()
            if item:
                groups.append(item)
            current = []
        else:
            current.append(character)
    item = ''.join(current).strip()
    if item:
        groups.append(item)
    return groups[:96]


_DEPENDENCY_NAME = re.compile(r'^([a-z0-9][a-z0-9+.-]*)(?::[a-z0-9-]+)?(?:\s*\((<<|<=|=|>=|>>)\s*([^()\s]+)\))?$', re.I)


def dependency_alternatives(group):
    result = []
    for alternative in group.split('|'):
        value = re.sub(r'\s*\[[^]]*\]\s*', ' ', alternative).strip()
        match = _DEPENDENCY_NAME.fullmatch(value)
        if match:
            result.append({'name': match.group(1), 'operator': match.group(2), 'version': match.group(3)})
    return result


def _query_installed(name, execute):
    result = execute(['/usr/bin/dpkg-query', '--show', '--showformat=${db:Status-Abbrev}\t${Version}', name])
    if result.returncode:
        return None
    fields = result.stdout.strip().split('\t', 1)
    if len(fields) != 2 or not fields[0].startswith('ii '):
        return None
    return fields[1].strip()


def _version_matches(actual, operator, expected, execute):
    if not operator:
        return True
    result = execute(['/usr/bin/dpkg', '--compare-versions', actual, operator, expected])
    return result.returncode == 0


def dependency_summary(expression, execute=_run):
    """Return conservative installed/missing state; never claims APT resolution."""
    rows, installed, missing, uncertain = [], 0, 0, 0
    for group in split_dependencies(expression):
        choices = dependency_alternatives(group)
        if not choices:
            rows.append({'expression': _short(group), 'state': 'unknown'})
            uncertain += 1
            continue
        satisfied = False
        for choice in choices:
            actual = _query_installed(choice['name'], execute)
            if actual is not None and _version_matches(actual, choice['operator'], choice['version'], execute):
                satisfied = True
                break
        state = 'installed' if satisfied else 'missing'
        rows.append({'expression': _short(group), 'state': state})
        if satisfied:
            installed += 1
        else:
            missing += 1
    return {'installed': installed, 'missing': missing, 'uncertain': uncertain, 'rows': rows}


def inspect_deb(value, execute=_run):
    file = regular_file(value, ('.deb',))
    fields = {name: _field(file['path'], name, execute) for name in
              ('Package', 'Version', 'Architecture', 'Installed-Size', 'Description', 'Depends', 'Pre-Depends',
               'Recommends', 'Conflicts')}
    package = _short(fields['Package'], 160)
    version = _short(fields['Version'], 160)
    architecture = _short(fields['Architecture'], 64)
    if not re.fullmatch(r'[a-z0-9][a-z0-9+.-]*', package) or not version or not architecture:
        raise LocalToolError('.deb meta verisi beklenen biçimde değil.')
    try:
        installed_size = int(fields['Installed-Size']) * 1024
    except ValueError:
        installed_size = None
    requirements = ', '.join(part for part in (fields['Pre-Depends'], fields['Depends']) if part)
    dependency = dependency_summary(requirements, execute)
    recommends = dependency_summary(fields['Recommends'], execute) if fields['Recommends'] else \
        {'installed': 0, 'missing': 0, 'uncertain': 0, 'rows': []}
    # Kurulu karsiligi ve gercek cakismalar (3.1 GDebi durumu icin).
    installed_version = _query_installed(package, execute)
    if installed_version is None:
        installed_state = 'not-installed'
    elif _version_matches(installed_version, '=', version, execute):
        installed_state = 'installed-same'
    elif _version_matches(installed_version, '>>', version, execute):
        installed_state = 'installed-newer'
    else:
        installed_state = 'installed-older'
    conflicts_installed = []
    for group in split_dependencies(fields['Conflicts'])[:32]:
        for choice in dependency_alternatives(group):
            actual = _query_installed(choice['name'], execute)
            if actual is not None and _version_matches(actual, choice['operator'], choice['version'], execute):
                conflicts_installed.append({'name': choice['name'], 'version': actual})
                break
    arch_result = execute(['/usr/bin/dpkg', '--print-architecture'])
    native_arch = arch_result.stdout.strip() if not arch_result.returncode else ''
    architecture_state = 'compatible' if architecture in ('all', native_arch) else 'different'
    return {**file, 'package': package, 'version': version, 'architecture': architecture,
            'native_architecture': native_arch, 'architecture_state': architecture_state,
            'installed_size': installed_size, 'installed_size_text': human_size(installed_size) if installed_size is not None else 'bilinmiyor',
            'description': _short(fields['Description'].splitlines()[0] if fields['Description'] else 'Açıklama yok.'),
            'description_full': _short(fields['Description'], 4000),
            'dependencies': dependency, 'recommends': recommends,
            'installed_state': installed_state, 'installed_version': installed_version,
            'conflicts_installed': conflicts_installed,
            'conflicts_text': _short(fields['Conflicts'], 1000)}


def deb_files(value, execute=_run, limit=400):
    """Paket icindeki dosyalari sinirli listeler (dpkg-deb --contents)."""
    file = regular_file(value, ('.deb',))
    result = execute(['/usr/bin/dpkg-deb', '--contents', file['path']], timeout=30)
    if result.returncode:
        detail = (result.stderr or result.stdout or 'okunamadı').strip().replace('\n', ' ')
        raise LocalToolError('.deb dosya listesi okunamadı: ' + detail[:400])
    files, total = [], 0
    for line in result.stdout.splitlines()[:20000]:
        parts = line.split(None, 5)
        if len(parts) < 6:
            continue
        total += 1
        if len(files) < limit:
            files.append(_short(parts[5], 300))
    return {'files': files, 'total': total, 'truncated': total > limit}


def apt_dry_run(value, execute=_run):
    """Kullanici yetkisiyle apt simulasyonu; durum rozeti ve kurulacaklar icin."""
    file = regular_file(value, ('.deb',))
    result = execute(['/usr/bin/apt-get', '--dry-run', '--yes', 'install', file['path']], timeout=60)
    install, configure = [], []
    for line in (result.stdout or '').splitlines():
        stripped = line.strip()
        if stripped.startswith('Inst '):
            name = stripped[5:].split(None, 1)[0].rstrip(')')
            if name and len(install) < 128:
                install.append(name)
        elif stripped.startswith('Conf '):
            name = stripped[5:].split(None, 1)[0].rstrip(')')
            if name and len(configure) < 128:
                configure.append(name)
    error = ''
    if result.returncode:
        detail = (result.stderr or result.stdout or '').strip()
        for candidate in detail.splitlines():
            if candidate.strip():
                error = _short(candidate, 300)
                break
    return {'ok': result.returncode == 0, 'install': install, 'configure': configure, 'error': error}


def _bool(value):
    return value is True or value == 1


def _text(value, limit=256):
    return value.strip()[:limit] if isinstance(value, str) else ''


def _mountpoints(value):
    if value is None:
        return []
    if not isinstance(value, list):
        raise LocalToolError('Disk listesi biçimi geçersiz.')
    return [_text(item, 1024) for item in value if isinstance(item, str) and item.strip()]


def flatten_blockdevices(nodes, parent=None):
    if not isinstance(nodes, list) or len(nodes) > 512:
        raise LocalToolError('Disk listesi biçimi geçersiz.')
    result = []
    for raw in nodes:
        if not isinstance(raw, dict):
            raise LocalToolError('Disk listesi biçimi geçersiz.')
        path, kind = _text(raw.get('path')), _text(raw.get('type'), 32).lower()
        name = _text(raw.get('name'), 128)
        if not path.startswith('/dev/') or not name or kind not in ('disk', 'part', 'rom', 'loop', 'lvm', 'crypt', 'raid'):
            raise LocalToolError('Disk listesi güvenli hedef bilgisi içermiyor.')
        size = raw.get('size')
        if type(size) is not int or size < 0:
            raise LocalToolError('Disk boyutu geçersiz.')
        item = {'path': path, 'name': name, 'type': kind, 'size': size,
                'rm': _bool(raw.get('rm')), 'ro': _bool(raw.get('ro')),
                'hotplug': _bool(raw.get('hotplug')), 'tran': _text(raw.get('tran'), 32).lower(),
                'model': _text(raw.get('model'), 160), 'serial': _text(raw.get('serial'), 160),
                'mountpoints': _mountpoints(raw.get('mountpoints')), 'parent': parent}
        result.append(item)
        children = raw.get('children', [])
        result.extend(flatten_blockdevices(children, path))
    return result


def block_inventory(payload):
    try:
        document = json.loads(payload)
    except (TypeError, ValueError) as error:
        raise LocalToolError('Disk listesi okunamadı.') from error
    if not isinstance(document, dict) or set(document) - {'blockdevices'} or 'blockdevices' not in document:
        raise LocalToolError('Disk listesi beklenen biçimde değil.')
    return flatten_blockdevices(document['blockdevices'])


def removable_targets(payload):
    inventory = block_inventory(payload)
    targets = []
    for disk in inventory:
        if disk['type'] != 'disk' or disk['ro']:
            continue
        # Only actual USB transports are candidates. A removable internal MMC,
        # optical drive, loop mapping or an arbitrary /dev path is never shown.
        if disk['tran'] != 'usb' or not (disk['rm'] or disk['hotplug']):
            continue
        # A root filesystem can sit behind partition -> crypt/LVM layers, not
        # just directly under the disk. Follow the parsed lsblk tree to a fixed
        # point before deciding whether this USB is safe to display.
        related = {disk['path']}
        while True:
            expanded = related | {item['path'] for item in inventory if item['parent'] in related}
            if expanded == related:
                break
            related = expanded
        descendants = [item for item in inventory if item['path'] in related]
        system = any(mount in ('/', '/boot', '/boot/efi') for item in descendants for mount in item['mountpoints'])
        if system:
            continue
        mounted = sorted({mount for item in descendants for mount in item['mountpoints']})
        label = ' · '.join(piece for piece in (disk['model'], disk['serial']) if piece) or 'USB disk'
        targets.append({**disk, 'mounted': mounted, 'label': label + ' · ' + human_size(disk['size'])})
    return sorted(targets, key=lambda item: item['path'])


def list_removable_targets(execute=_run):
    result = execute(['/usr/bin/lsblk', '--json', '--bytes', '--output',
                      'NAME,PATH,TYPE,RM,RO,TRAN,SIZE,MODEL,SERIAL,MOUNTPOINTS,HOTPLUG'])
    if result.returncode:
        detail = (result.stderr or result.stdout or 'çalıştırılamadı').strip().replace('\n', ' ')
        raise LocalToolError('Çıkarılabilir diskler listelenemedi: ' + detail[:400])
    return removable_targets(result.stdout)


def target_for_path(value, execute=_run):
    if not isinstance(value, str) or not re.fullmatch(r'/dev/[A-Za-z0-9._+-]{1,128}', value):
        raise LocalToolError('Disk hedefi geçersiz.')
    for target in list_removable_targets(execute):
        if target['path'] == value:
            return target
    raise LocalToolError('Hedef artık güvenli, çıkarılabilir USB disk değil.')


def event_line(kind, **values):
    payload = {'event': kind, **values}
    return EVENT_PREFIX + json.dumps(payload, ensure_ascii=False, separators=(',', ':'))


def parse_event(line):
    if not isinstance(line, str) or not line.startswith(EVENT_PREFIX) or len(line) > 16384:
        return None
    try:
        value = json.loads(line[len(EVENT_PREFIX):])
    except ValueError:
        return None
    return value if isinstance(value, dict) and isinstance(value.get('event'), str) else None
