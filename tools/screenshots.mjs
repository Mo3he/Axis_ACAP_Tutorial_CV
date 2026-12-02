#!/usr/bin/env node
// Create the camera images used in the lessons, straight to WebP.
//
//   export CAM=192.168.0.90 CAM_USER=root CAM_PASS=secret   (CAM_SCHEME=https for HTTPS)
//   npm run screenshots
//
// "detections" draws what cv_detect (lesson 3) sees on a camera snapshot, so
// cv_detect must be running. Point the camera at a neutral test scene: the
// image is published. Images are written as WebP only; no PNG or JPEG files
// are created.

import crypto from "node:crypto";
import path from "node:path";
import { fileURLToPath } from "node:url";
import sharp from "sharp";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const { CAM, CAM_USER, CAM_PASS } = process.env;
const SCHEME = process.env.CAM_SCHEME || "http";
if (!CAM || !CAM_USER || !CAM_PASS) {
  console.error("Set CAM, CAM_USER and CAM_PASS first (see Foundations lesson 0).");
  process.exit(1);
}
if (process.env.CAM_INSECURE === "1") process.env.NODE_TLS_REJECT_UNAUTHORIZED = "0";
const BASE = `${SCHEME}://${CAM}`;

// GET with Basic or Digest authentication, whichever the camera asks for.
async function get(urlPath) {
  const url = BASE + urlPath;
  const basic = "Basic " + Buffer.from(`${CAM_USER}:${CAM_PASS}`).toString("base64");
  let res = await fetch(url, { headers: { Authorization: basic } });
  const challenge = res.headers.get("www-authenticate") || "";
  if (res.status === 401 && /^Digest/i.test(challenge)) {
    const field = (name) => (challenge.match(new RegExp(`${name}="?([^",]+)"?`, "i")) || [])[1];
    const md5 = (s) => crypto.createHash("md5").update(s).digest("hex");
    const [realm, nonce, opaque] = [field("realm"), field("nonce"), field("opaque")];
    const cnonce = crypto.randomBytes(8).toString("hex");
    const ha1 = md5(`${CAM_USER}:${realm}:${CAM_PASS}`);
    const ha2 = md5(`GET:${urlPath}`);
    const response = md5(`${ha1}:${nonce}:00000001:${cnonce}:auth:${ha2}`);
    const header =
      `Digest username="${CAM_USER}", realm="${realm}", nonce="${nonce}", uri="${urlPath}", ` +
      `qop=auth, nc=00000001, cnonce="${cnonce}", response="${response}"` +
      (opaque ? `, opaque="${opaque}"` : "");
    res = await fetch(url, { headers: { Authorization: header } });
  }
  if (!res.ok) throw new Error(`${urlPath}: HTTP ${res.status}`);
  return Buffer.from(await res.arrayBuffer());
}

// The newest cv_detect line with objects, as [label, score, left, right, top, bottom].
async function latestDetections() {
  const log = (await get("/axis-cgi/admin/systemlog.cgi")).toString();
  const line = log
    .split("\n")
    .filter((l) => /cv_detect\[\d+\]: \[[\d.]+ ms\] \d+ objects?: /.test(l))
    .pop();
  if (!line) throw new Error("No detections from cv_detect in the log. Is it running, and does it see anything?");
  const list = line.replace(/.*objects?: /, "").split("; ");
  return list.map((item) => {
    const m = item.match(/^(.+) (\d+)% at x ([\d.]+)-([\d.]+) y ([\d.]+)-([\d.]+)$/);
    if (!m) throw new Error(`Cannot read "${item}"`);
    return [m[1], Number(m[2]), ...m.slice(3).map(Number)];
  });
}

// The model sees the middle square of the picture, so boxes are fractions of
// that square (see lesson 3). The parts it doesn't see are darkened.
async function detections() {
  const dets = await latestDetections();
  const snapshot = await get("/axis-cgi/jpg/image.cgi");
  const { width: W, height: H } = await sharp(snapshot).metadata();
  const S = Math.min(W, H);
  const ox = (W - S) / 2;
  const oy = (H - S) / 2;
  const k = W / 1280;
  let svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" font-family="Helvetica, Arial, sans-serif">`;
  if (ox > 0) {
    svg += `<rect x="0" y="0" width="${ox}" height="${H}" fill="#000" fill-opacity="0.45"/>`;
    svg += `<rect x="${ox + S}" y="0" width="${ox}" height="${H}" fill="#000" fill-opacity="0.45"/>`;
  }
  for (const [label, score, left, right, top, bottom] of dets) {
    const text = `${label} ${score}%`;
    const x = ox + left * S;
    const y = oy + top * S;
    svg += `<rect x="${x}" y="${y}" width="${(right - left) * S}" height="${(bottom - top) * S}" fill="none" stroke="#4ade80" stroke-width="${4 * k}"/>`;
    svg += `<rect x="${x - 2 * k}" y="${y - 34 * k}" width="${(text.length * 13 + 16) * k}" height="${34 * k}" fill="#4ade80"/>`;
    svg += `<text x="${x + 6 * k}" y="${y - 10 * k}" font-size="${22 * k}" font-weight="700" fill="#0b1a10">${text}</text>`;
  }
  svg += "</svg>";
  const drawn = await sharp(snapshot).composite([{ input: Buffer.from(svg) }]).toBuffer();
  const out = path.join(ROOT, "lessons/03-detect/images/detections.webp");
  await sharp(drawn).resize(960).webp({ quality: 80 }).toFile(out);
  console.log("saved", path.relative(ROOT, out), "with", dets.map((d) => `${d[0]} ${d[1]}%`).join(", "));
}

await detections();
