// The viewer reaches a running state in a real browser: cross-origin isolation, WASM runtime started, canvas sized.

import { openPage, withViewer } from "../devtools/browser_harness.mjs";

const directory = process.argv[2];
if (!directory) {
  console.error("usage: qa_BrowserSmoke.mjs <viewer-web directory>");
  process.exit(2);
}

const failures = [];
const expect = (condition, description) => {
  console.log(`  ${condition ? "ok  " : "FAIL"}  ${description}`);
  if (!condition) {
    failures.push(description);
  }
};

await withViewer(directory, async ({ server, browser }) => {
  const page = await openPage(browser, `${server.origin}/index.html`);

  expect(await page.waitFor("window.crossOriginIsolated === true"), "the page becomes cross-origin isolated");
  expect(await page.evaluate("typeof SharedArrayBuffer !== 'undefined'"), "SharedArrayBuffer is available to the threaded runtime");
  expect(await page.waitFor("!!document.getElementById('od-splash')?.classList.contains('done')"), "the launch screen is dismissed once the deck is shown");
  expect(await page.waitFor("(document.getElementById('canvas')?.width ?? 0) > 0"), "the canvas is sized");

  // only the failure prefix is asserted: the rest of the label is the overlay's own stage, which is cosmetic
  const status = await page.evaluate("(document.querySelector('#od-splash .status')||{}).textContent || ''");
  expect(!status.startsWith("failed"), `the launch screen reports no failure, got ${JSON.stringify(status)}`);

  if (failures.length > 0) {
    console.error("console output:\n  " + page.consoleLines.join("\n  "));
  }
  await page.close();
});

process.exit(failures.length === 0 ? 0 : 1);
