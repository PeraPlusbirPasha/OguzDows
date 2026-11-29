"""Small, optional web-only Istanbul details; no product or identity claims."""

ASSETS = ('atmosphere.js', 'istanbul-cat-body.webp', 'istanbul-cat-head.webp',
          'copper-teapot.webp', 'tea-glass.webp')


def markup(route):
    return f'''<aside class="istanbul-atmosphere" data-atmosphere data-motion="still" aria-label="Küçük bir İstanbul molası">
  <div class="wrap atmosphere-inner">
    <div class="atmosphere-note"><span class="eyebrow">KÜÇÜK BİR İSTANBUL MOLASI</span><p>Bir sarman, bir bardak çay.<br> Biraz da merak.</p><small>Kedi ve çaydanlık AI görselleridir; hareketler yalnızca bu sayfada, yerel olarak çalışır.</small></div>
    <div class="istanbul-cat" data-cat aria-hidden="true"><div class="cat-breath"><img class="cat-body" src="{route('web/istanbul-cat-body.webp')}" width="360" height="420" alt="" loading="lazy" decoding="async"><img class="cat-head" data-cat-head src="{route('web/istanbul-cat-head.webp')}" width="360" height="420" alt="" loading="lazy" decoding="async"></div></div>
    <div class="tea-corner" data-tea aria-hidden="true"><div class="tea-still-life"><svg class="tea-steam" viewBox="0 0 180 220" fill="none" aria-hidden="true" focusable="false"><g class="pot-steam"><path d="M139 68c-12-13 10-20 1-34s-2-22 4-30"/><path d="M144 68c11-12-9-22 0-37s2-20-3-30"/><path d="M136 69c-8-12 7-19 0-31s-1-20 5-27"/></g><g class="glass-steam"><path d="M155 153c-9-10 7-16 0-25s-1-15 3-21"/><path d="M160 153c7-10-6-14 0-24s1-14-3-21"/></g></svg><img class="copper-teapot" src="{route('web/copper-teapot.webp')}" width="352" height="356" alt="" loading="lazy" decoding="async"><img class="tea-glass" src="{route('web/tea-glass.webp')}" width="160" height="159" alt="" loading="lazy" decoding="async"></div></div>
    <div class="atmosphere-controls" data-atmosphere-controls hidden><button class="motion-toggle" type="button" data-motion-toggle aria-pressed="false"><svg viewBox="0 0 16 16" fill="none" aria-hidden="true" focusable="false"><path class="pause-symbol" d="M5 3v10M11 3v10"/><path class="play-symbol" d="m5 3 8 5-8 5Z"/></svg><span>Hareketi durdur</span></button><button class="atmosphere-hide" type="button" data-atmosphere-hide aria-label="Kedi ve çay süslemelerini gizle" title="Süslemeleri gizle">×</button></div>
  </div>
</aside>'''
