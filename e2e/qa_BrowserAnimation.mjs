// An animated slide moves in the browser as it does natively: two frames apart differ where the drawing moves (which
// proves frames advance; the page exposes no frame counter, and a wall-clock rate is flaky), and the deck's animation lines raise no note.

import { compareImages, decodePng } from "../devtools/png.mjs";
import { kHeadlessQuery, openPage, withViewer } from "../devtools/browser_harness.mjs";

const directory = process.argv[2];
if (!directory) {
  console.error("usage: qa_BrowserAnimation.mjs <viewer-web directory>");
  process.exit(2);
}

const failures = [];
const expect = (condition, description) => {
  console.log(`  ${condition ? "ok  " : "FAIL"}  ${description}`);
  if (!condition) {
    failures.push(description);
  }
};

const kMovingViews = ["svg-car", "svg-car-close"];

const shotOf = async (page) => decodePng(Buffer.from((await page.command("Page.captureScreenshot", { format: "png" })).result.data, "base64"));
const pause = (page, milliseconds) => page.evaluate(`new Promise((done) => setTimeout(done, ${milliseconds}))`);

await withViewer(directory, async ({ server, browser }) => {
    for (const view of kMovingViews) {
      const page = await openPage(browser, `${server.origin}/index.html?${kHeadlessQuery}#view=${view}&step=0`);
      expect(await page.waitFor(`(globalThis.gr4Location || '').includes('view=${view}&')`), `${view}: opens`);
      await pause(page, 1500);
      const before = await shotOf(page);
      await pause(page, 400);
      const after = await shotOf(page);
      const moved = compareImages(before, after);
      expect(moved.largestBlob >= 50, `${view}: moves, ${moved.differingCount} pixels changed in 0.4 s`);
      const notes = page.consoleLines.filter((line) => line.includes(":::animate"));
      expect(notes.length === 0, `${view}: its animation lines raise no note${notes.length > 0 ? `: ${notes[0]}` : ""}`);
      await page.close();
    }
  });

process.exit(failures.length === 0 ? 0 : 1);
