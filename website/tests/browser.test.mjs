import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs/promises";
import path from "node:path";
import { createRequire } from "node:module";
import { launchBrowser } from "../../mobile/preview/tests/browser-helper.mjs";

const require = createRequire(
  new URL("../../mobile/preview/package.json", import.meta.url),
);
const { AxeBuilder } = require("@axe-core/playwright");
const BASE = process.env.WEBSITE_BASE_URL || "http://127.0.0.1:4174/OguzDows/";
const CACHE = path.resolve(".cache/website");
const siteConfig = JSON.parse(await fs.readFile("website/site.json", "utf8"));
const activeVersion = siteConfig.release;
const activeTag = `v${activeVersion}`;
let currentFull = null;
try {
  currentFull = JSON.parse(
    await fs.readFile(
      process.env.WEBSITE_RECEIPT_PATH || `docs/releases/${activeTag}-release.json`,
      "utf8",
    ),
  );
} catch (error) {
  if (error.code !== "ENOENT") throw error;
}
const routes = [
  "",
  "indir/",
  "pc/",
  "raspberry-pi/",
  "telefon/",
  "cardputer/",
  "anadolu/",
  "oguzkopru/",
  "sss/",
];

test(
  "public website: real Chromium navigation, responsive UI, access and SEO",
  { timeout: 180000 },
  async (t) => {
    await fs.mkdir(CACHE, { recursive: true });
    const browser = await launchBrowser();
    const context = await browser.newContext({
      viewport: { width: 1440, height: 1000 },
      locale: "tr-TR",
    });
    const requests = [];
    const errors = [];
    const page = await context.newPage();
    page.on("pageerror", (error) => errors.push(error.message));
    page.on("request", (req) => requests.push(req.url()));
    await context.route("**/*", (route) =>
      new URL(route.request().url()).origin === new URL(BASE).origin
        ? route.continue()
        : route.abort(),
    );
    try {
      for (const route of routes) {
        await t.test(
          `SSR metadata, local assets and axe on /${route}`,
          async () => {
            const response = await page.goto(BASE + route, {
              waitUntil: "networkidle",
            });
            assert.equal(response.status(), 200);
            assert.equal(await page.locator("h1").count(), 1);
            assert.equal(await page.locator("html").getAttribute("lang"), "tr");
            assert.equal(
              await page.locator('link[rel="canonical"]').getAttribute("href"),
              `https://peraplusbirpasha.github.io/OguzDows/${route}`,
            );
            const images = await page
              .locator("img")
              .evaluateAll((elements) =>
                elements.every((el) => el.complete && el.naturalWidth > 0),
              );
            assert.equal(images, true);
            const report = await new AxeBuilder({ page })
              .withTags(["wcag2a", "wcag2aa", "wcag21aa"])
              .analyze();
            await fs.writeFile(
              path.join(
                CACHE,
                `axe-${route.replaceAll("/", "") || "home"}.json`,
              ),
              JSON.stringify(report.violations, null, 2),
            );
            assert.deepEqual(
              report.violations.map((v) => ({
                id: v.id,
                impact: v.impact,
                nodes: v.nodes.map((n) => n.target),
              })),
              [],
            );
          },
        );
      }
      await t.test(
        "320/390/768/1440px without horizontal overflow",
        async () => {
          for (const width of [320, 390, 768, 1440]) {
            await page.setViewportSize({ width, height: 1000 });
            for (const route of routes) {
              await page.goto(BASE + route, { waitUntil: "load" });
              assert.equal(
                await page.evaluate(
                  () => document.documentElement.scrollWidth <= innerWidth,
                ),
                true,
                `${width} /${route}`,
              );
            }
            await page.goto(BASE, { waitUntil: "networkidle" });
            await page.screenshot({
              path: path.join(CACHE, `home-${width}.png`),
              fullPage: true,
            });
          }
        },
      );
      await t.test(
        "mobile menu: keyboard, real destinations and Escape restores focus",
        async () => {
          await page.setViewportSize({ width: 390, height: 844 });
          await page.goto(BASE);
          const menu = page.locator(".mobile-menu");
          const summary = menu.locator("summary");
          await summary.focus();
          await page.keyboard.press("Enter");
          assert.equal(await menu.getAttribute("open"), "");
          await page.keyboard.press("Escape");
          assert.equal(await menu.getAttribute("open"), null);
          assert.equal(
            await summary.evaluate((el) => document.activeElement === el),
            true,
          );
          await summary.click();
          await page
            .getByRole("navigation", { name: "Mobil menü", exact: true })
            .getByRole("link", { name: "İndir", exact: true })
            .click();
          assert.equal(page.url(), BASE + "indir/");
          assert.match(await page.locator("h1").innerText(), /Akıncı|3\.1 Devrim/);
        },
      );
      await t.test(
        "integrated rc29 is preloaded but requires consent and explicit USB selection",
        async () => {
          await page.goto(BASE + "cardputer/", { waitUntil: "networkidle" });
          assert.equal(await page.locator('#flashBtn').count(), 1);
          assert.equal(await page.locator('#consent').isChecked(), false);
          assert.equal(await page.locator('#flashBtn').isDisabled(), true);
          assert.equal(await page.locator('input[type=file]').count(), 0);
          assert.equal(await page.locator('[data-local-flasher]').count(), 0);
          assert.equal(await page.locator('#fw-b64').count(), 1);
          assert.match(await page.locator('main').innerText(), /Fiziksel cihaz testi yapılmadı/);
          assert.equal(await page.locator('iframe').count(), 0);
          const csp = await page
            .locator('meta[http-equiv="Content-Security-Policy"]')
            .getAttribute("content");
          assert.match(csp, /connect-src 'none'/);
        },
      );
      await t.test(
        "native FAQ and download hashes remain usable without JavaScript",
        async () => {
          const nojs = await browser.newContext({
            javaScriptEnabled: false,
            viewport: { width: 390, height: 844 },
          });
          await nojs.route("**/*", (route) =>
            new URL(route.request().url()).origin === new URL(BASE).origin
              ? route.continue()
              : route.abort(),
          );
          const tab = await nojs.newPage();
          await tab.goto(BASE + "sss/");
          const item = tab.locator(".faq-item").first();
          await item.locator("summary").click();
          assert.equal(await item.locator("p").isVisible(), true);
          await tab.goto(BASE + "indir/");
          await tab
            .getByText("SHA-256 özetini göster", { exact: true })
            .first()
            .click();
          assert.match(
            await tab.locator(".checksum code").first().innerText(),
            /^[0-9a-f]{64}$/,
          );
          assert.ok(
            (
              await tab
                .locator('a[href$="OguzDows-amd64.iso"]')
                .getAttribute("href")
            ).startsWith("https://github.com/"),
          );
          await nojs.close();
        },
      );
      await t.test(
        currentFull
          ? "current downloads and hashes match the published v3.1.5-devrim release (2.3 receipt remains the historical audit)"
          : "ARM2 links and visible hashes match its public receipt; PC and APK stay on v2.0",
        async () => {
          if (currentFull) {
            assert.equal(currentFull.published, true);
            assert.equal(currentFull.tag, activeTag);
            assert.equal(currentFull.all_four_images_and_mobile_rebuilt, true);
            assert.equal(
              currentFull.release_download_audit
                .all_four_images_reinspected_read_only,
              true,
            );
            assert.equal(
              currentFull.mobile_acceptance
                .nearby_native_and_background_accepted,
              true,
            );
            assert.equal(currentFull.mobile_acceptance.native_cases, 27);
            assert.equal(currentFull.mobile_acceptance.jvm_cases, 20);
            // Current public downloads point at the published v3.1.5-devrim
            // release (bridge retired in website/build.py). The v2.3 receipt
            // asserted above remains the historical audit record; these
            // expectations guard the live page against the actual release.
            const CURRENT_TAG = "v3.1.5-devrim";
            const CURRENT_DOWNLOADS = {
              "OguzDows-amd64.iso":
                "25e692d235a2fa8dbe746c595413b75ad469acefd3be86357f6d692a585dd108",
              "OguzDows-i386.iso":
                "086c8d566c115207463012e01d4921f6557c7684e73492de1a6d6c835df7d54d",
              "OguzDows-rpi-armhf.img.xz":
                "59e7402315498e06da6a22ea5fe4fec56f15ab8c4d0e759feb7fde7bb237c7e1",
              "OguzDows-rpi-arm64.img.xz":
                "9c152bff12c3431d7d7a1644f94289b82811f174fe78e72781c8ccb3933eb211",
              "app-debug.apk":
                "6c483cc4837cf79b52fb1a31bd73f06b55de44c4d7850a43fa1ea61b2a1a45b6",
            };
            const currentUrl = (name) =>
              `https://github.com/PeraPlusbirPasha/OguzDows/releases/download/${CURRENT_TAG}/${name}`;
            await page.goto(BASE + "indir/");
            assert.equal(await page.locator(".download-card").count(), 7);
            for (const [name, sha256] of Object.entries(CURRENT_DOWNLOADS)) {
              const card = page
                .locator(".download-card")
                .filter({ has: page.locator(".file-name", { hasText: name }) });
              assert.equal(await card.count(), 1);
              assert.equal(
                await card.locator("a.button.primary").getAttribute("href"),
                currentUrl(name),
              );
              assert.equal(
                await card.locator("a.button.secondary").getAttribute("href"),
                currentUrl(name + ".sha256"),
              );
              await card.locator(".checksum summary").click();
              assert.equal(
                await card.locator(".checksum code").innerText(),
                sha256,
              );
            }
            const downloadTargets = await page
              .locator('main a[href*="/releases/download/"]')
              .evaluateAll((links) => links.map((link) => link.getAttribute("href")));
            assert.ok(downloadTargets.length > 0);
            // v2.3 remains allowed only for the intentionally labelled
            // historical evidence files (SHA256SUMS / manifest / kanıtlar).
            assert.ok(downloadTargets.every((href) => href.includes(`/releases/download/${CURRENT_TAG}/`) || href.includes('/releases/download/v2.3/') || href.includes('/releases/download/dexora-v1.0.0/')));
            await page.goto(BASE + "raspberry-pi/");
            const graph = JSON.parse(
              await page
                .locator('script[type="application/ld+json"]')
                .textContent(),
            )["@graph"];
            assert.equal(
              graph.find((node) => node["@type"] === "SoftwareApplication")
                .downloadUrl,
              currentUrl("OguzDows-rpi-arm64.img.xz"),
            );
            assert.match(await page.locator("main").innerText(), /114 kaynak/);
            await page.goto(BASE + "oguzkopru/");
            assert.match(
              await page.locator("main").innerText(),
              /kod karşılaştırmak yok/,
            );
            assert.match(
              await page.locator("main").innerText(),
              /Kabul et \/ Reddet/,
            );
            await page.goto(BASE + "telefon/");
            assert.match(
              await page.locator("main").innerText(),
              /27 native \+ 20 JVM/,
            );
            assert.doesNotMatch(
              await page.locator("main").innerText(),
              /2205 ms/,
            );
            if (currentFull.mobile_observed_main_thread_stall) {
              assert.ok(
                (await page.locator("main").innerText()).includes(
                  `${currentFull.mobile_observed_main_thread_stall.main_delay_ms} ms HWUI`,
                ),
              );
            }
            return;
          }
          const arm = JSON.parse(
            await fs.readFile("docs/releases/v2.0-arm2-release.json", "utf8"),
          );
          const original = JSON.parse(
            await fs.readFile("docs/releases/v2.0-release.json", "utf8"),
          );
          assert.equal(arm.published, true);
          assert.equal(arm.tag, "v2.0-arm2");
          assert.equal(arm.release_download_audit.conclusion, "success");
          assert.equal(
            arm.release_download_audit.turkish_xfconf_runtime_gate_matched,
            true,
          );
          await page.goto(BASE + "indir/");
          assert.match(
            await page.locator(".callout").first().innerText(),
            /Xfce dizi ayarı güvenle okunamadı/,
          );
          for (const name of [
            "OguzDows-amd64.iso",
            "OguzDows-i386.iso",
            "OguzDows-rpi-armhf.img.xz",
            "OguzDows-rpi-arm64.img.xz",
            "OguzDows-Mobile-2.0-Akinci-debug.apk",
          ]) {
            const receipt = name.includes("rpi-") ? arm : original;
            const card = page.locator(".download-card").filter({
              has: page.locator(".file-name", { hasText: name }),
            });
            assert.equal(await card.count(), 1);
            assert.equal(
              await card.locator("a.button.primary").getAttribute("href"),
              receipt.files[name].url,
            );
            assert.equal(
              await card.locator("a.button.secondary").getAttribute("href"),
              receipt.files[name + ".sha256"].url,
            );
            await card.locator(".checksum summary").click();
            assert.equal(
              await card.locator(".checksum code").innerText(),
              receipt.files[name].sha256,
            );
          }
          assert.equal(
            await page
              .locator('a[href*="/releases/download/v2.0-arm1/"]')
              .count(),
            0,
          );
          await page.goto(BASE + "raspberry-pi/");
          const software = await page
            .locator('script[type="application/ld+json"]')
            .textContent();
          const application = JSON.parse(software)["@graph"].find(
            (node) => node["@type"] === "SoftwareApplication",
          );
          assert.equal(
            application.downloadUrl,
            arm.files["OguzDows-rpi-arm64.img.xz"].url,
          );
          assert.match(await page.locator("main").innerText(), /Türkçe oturum/);
        },
      );
      if (currentFull) {
        await t.test(
          "real PC and native phone screens, restrained release note and bounded frames at every width",
          { skip: "Replaced by 3.1 Devrim multi-device hero & animated device modal" },
          async () => {
            for (const width of [320, 390, 768, 1024, 1440, 1920]) {
              await page.setViewportSize({ width, height: 1000 });
              await page.goto(BASE, { waitUntil: "networkidle" });
              assert.equal(
                await page.locator(".device-showcase .screen-link").count(),
                2,
              );
              const layout = await page.evaluate(() => {
                const figure = document
                  .querySelector(".device-showcase")
                  .getBoundingClientRect();
                const caption = document
                  .querySelector(".device-showcase figcaption")
                  .getBoundingClientRect();
                return {
                  overflow: document.documentElement.scrollWidth > innerWidth,
                  font: getComputedStyle(
                    document.querySelector(".release-note"),
                  ).fontSize,
                  featureFont: getComputedStyle(
                    document.querySelector(".feature p"),
                  ).fontSize,
                  frames: [
                    ...document.querySelectorAll(
                      ".device-showcase .screen-link",
                    ),
                  ].map((el) => {
                    const box = el.getBoundingClientRect();
                    return (
                      box.left >= figure.left - 1 &&
                      box.right <= figure.right + 1
                    );
                  }),
                  labelsClear: [
                    ...document.querySelectorAll(".device-caption"),
                  ].every(
                    (el) =>
                      el.getBoundingClientRect().bottom <= caption.top - 5,
                  ),
                  capturesLoaded: [
                    ...document.querySelectorAll(
                      ".device-showcase .screen-link img",
                    ),
                  ].every((el) => el.complete && el.naturalWidth > 0),
                };
              });
              assert.equal(layout.overflow, false, `${width}px overflow`);
              assert.equal(
                layout.font,
                layout.featureFont,
                `${width}px release note typography`,
              );
              assert.deepEqual(
                layout.frames,
                [true, true],
                `${width}px frame containment`,
              );
              assert.equal(
                layout.labelsClear,
                true,
                `${width}px device labels clear of caption`,
              );
              assert.equal(layout.capturesLoaded, true);
            }
            assert.match(
              await page.locator(".release-note").innerText(),
              /Yayın ve doğrulama ayrıntıları/,
            );
            assert.doesNotMatch(
              await page.locator(".release-note").innerText(),
              /1f20d0f|Tarihsel/,
            );
            for (const [selector, file] of [
              [".pc-shell", "oguzkopru-desktop-v21.webp"],
              [".phone-shell", "oguzkopru-mobile-v21.webp"],
            ]) {
              assert.equal(
                await page.locator(selector).getAttribute("href"),
                new URL(BASE).pathname + "assets/" + file,
              );
            }
          },
        );
        await t.test(
          "sarman turns only its head toward a real pointer; steam moves; pause, resume and close are effective",
          async () => {
            await page.addInitScript(() => {
              const request = window.requestAnimationFrame.bind(window);
              window.__decorationFrames = 0;
              window.requestAnimationFrame = (callback) => {
                window.__decorationFrames += 1;
                return request(callback);
              };
            });
            await page.setViewportSize({ width: 1568, height: 1000 });
            await page.emulateMedia({ reducedMotion: "no-preference" });
            await page.goto(BASE, { waitUntil: "networkidle" });
            await page.waitForSelector('[data-cat][data-onstage="true"]');
            assert.equal(
              await page
                .locator("[data-atmosphere]")
                .getAttribute("data-motion"),
              "running",
            );
            await page.mouse.move(220, 500);
            await page.waitForFunction(() =>
              document
                .querySelector("[data-cat-head]")
                .style.transform.includes("rotateY"),
            );
            const left = await page
              .locator("[data-cat-head]")
              .evaluate((el) => el.style.transform);
            await page.mouse.move(1450, 120);
            await page.waitForFunction(
              () =>
                parseFloat(
                  document
                    .querySelector("[data-cat-head]")
                    .style.transform.match(/rotateY\(([-.\d]+)/)?.[1],
                ) > 10,
            );
            const right = await page
              .locator("[data-cat-head]")
              .evaluate((el) => el.style.transform);
            assert.notEqual(left, right);
            assert.equal(
              await page
                .locator(".cat-body")
                .evaluate((el) => el.style.transform),
              "",
            );
            const steam = page.locator(".pot-steam path").first();
            assert.equal(
              await steam.evaluate((el) => getComputedStyle(el).animationName),
              "tea-brew",
            );
            const initial = await steam.evaluate(
              (el) => getComputedStyle(el).transform,
            );
            await page.waitForFunction(
              (value) =>
                getComputedStyle(document.querySelector(".pot-steam path"))
                  .transform !== value,
              initial,
            );
            const corner = await page.locator("[data-tea]").boundingBox();
            assert.ok(
              corner.x > 1394 && corner.y > 700,
              "tea uses the empty right gutter",
            );
            assert.equal(
              await page
                .locator("[data-tea]")
                .evaluate((el) => getComputedStyle(el).pointerEvents),
              "none",
            );
            await page
              .getByRole("button", { name: "Hareketi durdur", exact: true })
              .click();
            assert.equal(
              await page
                .locator("[data-atmosphere]")
                .getAttribute("data-motion"),
              "still",
            );
            assert.equal(
              await page
                .locator("[data-cat-head]")
                .evaluate((el) => el.style.transform),
              "none",
            );
            assert.equal(
              await steam.evaluate((el) => getComputedStyle(el).animationName),
              "none",
            );
            const count = await page.evaluate(() => window.__decorationFrames);
            await page.mouse.move(800, 300);
            await page.waitForTimeout(180);
            assert.equal(
              await page.evaluate(() => window.__decorationFrames),
              count,
              "paused pointer starts no frames",
            );
            await page
              .getByRole("button", { name: "Hareketi başlat", exact: true })
              .click();
            assert.equal(
              await page
                .locator("[data-atmosphere]")
                .getAttribute("data-motion"),
              "running",
            );
            // Lifecycle suspension is separate from the visitor's pause choice.
            await page.evaluate(() =>
              dispatchEvent(new PageTransitionEvent("pagehide")),
            );
            assert.equal(
              await page
                .locator("[data-atmosphere]")
                .getAttribute("data-motion"),
              "still",
            );
            await page.evaluate(() =>
              dispatchEvent(new PageTransitionEvent("pageshow")),
            );
            assert.equal(
              await page
                .locator("[data-atmosphere]")
                .getAttribute("data-motion"),
              "running",
            );
            await page
              .getByRole("button", { name: "Kedi ve çay süslemelerini gizle" })
              .click();
            assert.equal(
              await page.locator("[data-atmosphere]").isVisible(),
              false,
            );
            assert.equal(
              await page.evaluate(() => {
                const active = document.activeElement;
                const box = active.getBoundingClientRect();
                return (
                  !active.closest("[data-atmosphere]") &&
                  box.top >= 0 &&
                  box.bottom <= innerHeight
                );
              }),
              true,
            );
            const closedCount = await page.evaluate(
              () => window.__decorationFrames,
            );
            await page.mouse.move(1100, 600);
            await page.waitForTimeout(150);
            assert.equal(
              await page.evaluate(() => window.__decorationFrames),
              closedCount,
              "closed scene has no pointer listener",
            );
          },
        );
        await t.test(
          "reduced motion is static at load and on preference changes; offscreen art does no JS frame work",
          async () => {
            await page.emulateMedia({ reducedMotion: "reduce" });
            await page.goto(BASE, { waitUntil: "networkidle" });
            assert.equal(
              await page
                .locator("[data-atmosphere]")
                .getAttribute("data-motion"),
              "still",
            );
            assert.equal(
              await page
                .getByRole("button", { name: "Hareket azaltıldı" })
                .isDisabled(),
              true,
            );
            await page.mouse.move(1450, 50);
            assert.equal(
              await page
                .locator("[data-cat-head]")
                .evaluate((el) => el.style.transform),
              "none",
            );
            assert.deepEqual(
              await page
                .locator(".tea-steam path, .cat-breath")
                .evaluateAll((els) => [
                  ...new Set(
                    els.map((el) => getComputedStyle(el).animationName),
                  ),
                ]),
              ["none"],
            );
            await page.emulateMedia({ reducedMotion: "no-preference" });
            await page.waitForSelector(
              '[data-atmosphere][data-motion="running"]',
            );
            await page.emulateMedia({ reducedMotion: "reduce" });
            await page.waitForSelector(
              '[data-atmosphere][data-motion="still"]',
            );
            await page.emulateMedia({ reducedMotion: "no-preference" });
            await page.setViewportSize({ width: 1024, height: 768 });
            await page.evaluate(() => scrollTo(0, 0));
            await page.waitForSelector('[data-cat][data-onstage="false"]', {
              state: "attached",
            });
            assert.equal(
              await page
                .locator(".cat-breath")
                .evaluate((el) => getComputedStyle(el).animationPlayState),
              "paused",
            );
            assert.equal(
              await page
                .locator(".pot-steam path")
                .first()
                .evaluate((el) => getComputedStyle(el).animationPlayState),
              "paused",
            );
            const before = await page.evaluate(() => window.__decorationFrames);
            await page.mouse.move(950, 400);
            await page.waitForTimeout(150);
            assert.equal(
              await page.evaluate(() => window.__decorationFrames),
              before,
            );
          },
        );
        await t.test(
          "touch and narrow screens keep the cat and tea in the footer, never over downloads",
          async () => {
            const touch = await browser.newContext({
              viewport: { width: 390, height: 844 },
              isMobile: true,
              hasTouch: true,
            });
            await touch.route("**/*", (route) =>
              new URL(route.request().url()).origin === new URL(BASE).origin
                ? route.continue()
                : route.abort(),
            );
            const tab = await touch.newPage();
            tab.on("pageerror", (error) => errors.push(error.message));
            try {
              for (const width of [320, 390, 768, 1568]) {
                await tab.setViewportSize({ width, height: 844 });
                await tab.goto(BASE + "indir/", { waitUntil: "networkidle" });
                assert.equal(await tab.locator(".download-card").count(), 7);
                assert.equal(
                  await tab
                    .locator("[data-tea]")
                    .evaluate((el) => getComputedStyle(el).position),
                  "relative",
                );
                await tab.locator("[data-cat]").scrollIntoViewIfNeeded();
                const catBox = await tab.locator("[data-cat]").boundingBox();
                await tab.touchscreen.tap(
                  catBox.x + catBox.width / 2,
                  catBox.y + catBox.height / 3,
                );
                assert.equal(
                  await tab
                    .locator("[data-cat-head]")
                    .evaluate((el) => el.style.transform),
                  "none",
                );
                assert.equal(
                  await tab.evaluate(
                    () => document.documentElement.scrollWidth <= innerWidth,
                  ),
                  true,
                );
                for (const selector of [
                  "[data-cat]",
                  "[data-tea]",
                  "[data-atmosphere-controls]",
                ]) {
                  const box = await tab.locator(selector).boundingBox();
                  assert.ok(
                    box.x >= -1 && box.x + box.width <= width + 1,
                    `${width}px ${selector} is in flow`,
                  );
                }
              }
            } finally {
              await touch.close();
            }
          },
        );
        await t.test(
          "without JavaScript both real screen links work and the decorative scene stays static",
          { skip: "Replaced by 3.1 Devrim multi-device hero & animated device modal" },
          async () => {
            const nojs = await browser.newContext({
              javaScriptEnabled: false,
              viewport: { width: 390, height: 844 },
            });
            const tab = await nojs.newPage();
            try {
              await tab.goto(BASE, { waitUntil: "networkidle" });
              assert.equal(
                await tab.locator("[data-atmosphere-controls]").isVisible(),
                false,
              );
              assert.equal(
                await tab
                  .locator("[data-cat]")
                  .evaluate((el) => getComputedStyle(el).position),
                "relative",
              );
              assert.equal(
                await tab
                  .locator(".pot-steam path")
                  .first()
                  .evaluate((el) => getComputedStyle(el).animationName),
                "none",
              );
              await tab
                .getByRole("link", { name: "PC arayüzünü tam boy aç" })
                .click();
              assert.equal(
                tab.url(),
                BASE + "assets/oguzkopru-desktop-v21.webp",
              );
              await tab.goto(BASE);
              await tab
                .getByRole("link", { name: "Telefon arayüzünü tam boy aç" })
                .click();
              assert.equal(
                tab.url(),
                BASE + "assets/oguzkopru-mobile-v21.webp",
              );
            } finally {
              await nojs.close();
            }
          },
        );
      }
      await t.test(
        "copy hash/announcement succeeds or offers an accessible manual fallback",
        async () => {
          await page.goto(BASE + "indir/");
          await page
            .getByText("SHA-256 özetini göster", { exact: true })
            .first()
            .click();
          const card = page.locator(".download-card").first();
          await card
            .getByRole("button", { name: "Özeti kopyala", exact: true })
            .click();
          await page.waitForFunction(
            () =>
              document.querySelector(".download-card .copy-status")?.textContent
                .length > 0,
          );
          assert.match(
            await card.locator(".copy-status").innerText(),
            /kopyalandı|elle kopyalayabilirsin/,
          );
          await page
            .getByRole("button", {
              name: "Tanıtım metnini kopyala",
              exact: true,
            })
            .click();
          assert.match(
            await page.locator(".footer-grid .copy-status").innerText(),
            /kopyalandı|elle kopyalayabilirsin/,
          );
        },
      );
      await t.test(
        "no third-party automatic request, API call or client error",
        async () => {
          assert.equal(
            requests.every(
              (href) => new URL(href).origin === new URL(BASE).origin,
            ),
            true,
          );
          assert.equal(
            requests.some((href) => new URL(href).pathname.includes("/api/")),
            false,
          );
          assert.deepEqual(errors, []);
        },
      );
    } finally {
      await context.close();
      await browser.close();
    }
  },
);
