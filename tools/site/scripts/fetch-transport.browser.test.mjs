import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { resolve } from "node:path";
import { after, before, test } from "node:test";
import { pathToFileURL } from "node:url";

const playwright = process.env.LUX_PLAYWRIGHT_PATH
  ? await import(pathToFileURL(resolve(process.env.LUX_PLAYWRIGHT_PATH)))
  : await import("playwright");
const browserName = process.env.LUX_BROWSER || "chromium";
if (!["chromium", "firefox", "webkit"].includes(browserName)) {
  throw new Error(`Unsupported browser: ${browserName}`);
}

let browser;
let pageServer;
let mediaServer;
let pageOrigin;
let mediaOrigin;
let page;
const streams = new Map();

async function listen(server) {
  await new Promise((resolveListen, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolveListen);
  });
  return `http://127.0.0.1:${server.address().port}`;
}

async function closeServer(server) {
  if (!server?.listening) return;
  server.closeAllConnections();
  await new Promise((resolveClose, reject) => server.close(error => error ? reject(error) : resolveClose()));
}

before(async () => {
  const source = await readFile(new URL("../../../web/fetch_transport.mjs", import.meta.url));
  pageServer = createServer((request, response) => {
    if (request.url === "/fetch_transport.mjs") {
      response.writeHead(200, { "content-type": "text/javascript" }).end(source);
    } else {
      response.writeHead(200, { "content-type": "text/html" }).end("<!doctype html>");
    }
  });
  mediaServer = createServer((request, response) => {
    if (request.url === "/blocked") {
      response.writeHead(200).end("blocked");
      return;
    }
    if (request.url === "/range") {
      response.writeHead(206, {
        "access-control-allow-origin": "*",
        "access-control-expose-headers": "content-range",
        "content-range": "bytes 5-7/8",
        "x-private": "hidden"
      }).end(request.headers.range || "missing");
      return;
    }
    if (request.url !== "/stream" && request.url !== "/cancel") {
      response.writeHead(404).end();
      return;
    }
    let closed;
    const disconnected = new Promise(resolveClosed => { closed = resolveClosed; });
    response.on("close", closed);
    streams.set(request.url, { response, disconnected });
    response.writeHead(200, { "access-control-allow-origin": "*" });
    response.write(Buffer.from([1, 2]));
  });
  pageOrigin = await listen(pageServer);
  mediaOrigin = await listen(mediaServer);
  browser = await playwright[browserName].launch({ headless: true });
  page = await browser.newPage();
  await page.goto(pageOrigin);
  await page.evaluate(async () => { await import("/fetch_transport.mjs"); });
});

after(async () => {
  await browser?.close();
  await closeServer(pageServer);
  await closeServer(mediaServer);
});

async function start(path, extra = {}) {
  await page.evaluate(({ url, extraRequest }) => {
    const events = [];
    const transport = globalThis.LuxFetchTransport.createFetchTransport();
    const callbacks = {
      response: value => events.push(["response", value]),
      chunk: (value, time) => events.push(["chunk", Array.from(value), time]),
      complete: value => events.push(["complete", value]),
      error: (code, detail) => events.push(["error", code, detail]),
      ended: () => events.push(["ended"])
    };
    const request = {
      url,
      method: "GET",
      headers: [],
      range: null,
      body: null,
      includeCredentials: false,
      connectTimeoutMs: 5000,
      maxRedirects: 20,
      priority: "normal",
      ...extraRequest
    };
    const handle = transport.start(request, callbacks);
    globalThis.fetchTest = { events, handle };
  }, { url: `${mediaOrigin}${path}`, extraRequest: extra });
}

async function waitForEvent(name) {
  await page.waitForFunction(eventName => globalThis.fetchTest.events.some(event => event[0] === eventName), name);
}

async function events() {
  return page.evaluate(() => globalThis.fetchTest.events);
}

test("delivers response bytes before the server finishes the body", { timeout: 15000 }, async () => {
  await start("/stream");
  await waitForEvent("chunk");
  const partial = await events();
  assert.equal(partial[0][0], "response");
  assert.ok(partial.slice(1).every(event => event[0] === "chunk"));
  const firstBytes = partial.slice(1).flatMap(event => event[1]);
  assert.ok(firstBytes.length > 0);
  assert.deepEqual(firstBytes, [1, 2].slice(0, firstBytes.length));
  assert.equal(streams.get("/stream").response.writableEnded, false);

  streams.get("/stream").response.end(Buffer.from([3, 4]));
  await waitForEvent("ended");
  const complete = await events();
  const chunks = complete.filter(event => event[0] === "chunk");
  assert.equal(complete[0][0], "response");
  assert.deepEqual(complete.slice(-2).map(event => event[0]), ["complete", "ended"]);
  assert.ok(chunks.length >= 2);
  assert.deepEqual(chunks.flatMap(event => event[1]), [1, 2, 3, 4]);
  assert.ok(chunks.at(-1)[2] >= chunks[0][2]);
  assert.equal(complete.at(-2)[1].bodyBytes, 4);
});

test("cancelling an active body read closes the server connection without completion or error", { timeout: 15000 }, async () => {
  await start("/cancel");
  await waitForEvent("chunk");
  const stream = streams.get("/cancel");
  await page.evaluate(() => globalThis.fetchTest.handle.cancel());
  await waitForEvent("ended");
  await stream.disconnected;
  assert.equal(stream.response.writableFinished, false);
  const result = await events();
  assert.equal(result[0][0], "response");
  assert.equal(result.at(-1)[0], "ended");
  assert.ok(result.slice(1, -1).length > 0);
  assert.ok(result.slice(1, -1).every(event => event[0] === "chunk"));
});

test("cross-origin response without CORS is diagnosed as a network or CORS failure", { timeout: 15000 }, async () => {
  await start("/blocked");
  await waitForEvent("ended");
  const result = await events();
  assert.deepEqual(result.map(event => event[0]), ["error", "ended"]);
  assert.equal(result[0][1], "UNAVAILABLE");
  assert.match(result[0][2], /probable CORS failure or network error/);
});

test("cross-origin range exposes only permitted response headers", { timeout: 15000 }, async () => {
  await start("/range", { range: { offset: 5, length: 3 } });
  await waitForEvent("ended");
  const result = await events();
  assert.equal(result[0][0], "response");
  assert.equal(result[0][1].status, 206);
  const headers = Object.fromEntries(result[0][1].headers);
  assert.equal(headers["content-range"], "bytes 5-7/8");
  assert.equal(headers["x-private"], undefined);
  assert.equal(result.at(-2)[0], "complete");
  assert.equal(new TextDecoder().decode(new Uint8Array(result.slice(1, -2).flatMap(event => event[1]))), "bytes=5-7");
});
