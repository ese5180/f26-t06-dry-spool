"use client";

import Image from 'next/image';
import { useLayoutEffect, useRef } from 'react';

// Bounds in the original product render, including the filament visible through the spokes.
const winding = {left: 409, top: 219, right: 882, bottom: 757};

function paintFilament(image, canvas, hex) {
  if (!canvas) return;
  canvas.hidden = true;
  if (!image?.complete || !image.naturalWidth || !/^#[\da-f]{6}$/i.test(hex)) return;
  const context = canvas.getContext('2d', {willReadFrequently:true});
  if (!context) return;

  // The overlay is transparent everywhere outside the winding.
  const width = Math.min(1268, Math.max(image.naturalWidth,
    Math.ceil(image.clientWidth * window.devicePixelRatio)));
  const scale = width / 1268;
  canvas.width = width;
  canvas.height = Math.round(1240 * scale);
  const x = Math.floor(winding.left * scale), y = Math.floor(winding.top * scale);
  const w = Math.ceil(winding.right * scale) - x, h = Math.ceil(winding.bottom * scale) - y;
  context.drawImage(image, 0, 0, width, canvas.height);
  const patch = context.getImageData(x, y, w, h);
  context.clearRect(0, 0, width, canvas.height);
  const swatch = hex.slice(1).match(/../g).map(channel => parseInt(channel, 16));
  const pixels = patch.data;
  for (let i = 0; i < pixels.length; i += 4) {
    const r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
    // Orange chroma gives a soft edge at the dark rim and each spoke.
    const coverage = Math.max(0, Math.min(1, ((r - b) / Math.max(1, r) - 0.4) / 0.43,
      (r - g) / 22));
    pixels[i + 3] *= coverage;
    if (!coverage) continue;
    const light = (0.35 * r + 0.62 * g + 0.03 * b) / 158;
    const shade = Math.min(1, light);
    const highlight = Math.max(0, light - 1);
    for (let c = 0; c < 3; c++) {
      const base = 12 + 0.88 * swatch[c];
      pixels[i + c] = base * shade + (255 - base) * highlight;
    }
  }
  context.putImageData(patch, x, y);
  canvas.hidden = false;
}

export default function ProductView({color, state}) {
  const image = useRef(null), overlay = useRef(null);
  const showFilament = state === 'loaded' || state === 'identified';
  const src = {identified:'/dryspool-carbon.png', loaded:'/dryspool-carbon.png', empty:'/dryspool-empty.png', pending:'/dryspool-identifying.png'}[state];
  useLayoutEffect(() => { if (showFilament) paintFilament(image.current, overlay.current, color); }, [color,showFilament,state]);
  return <div className="product-view" aria-hidden="true"><div className="product-render">
    <Image key={src} ref={image} src={src} width={1268} height={1240}
      sizes="(max-width: 900px) 200px, 370px" alt="" loading="eager" fetchPriority="high"
      onLoad={event => { if (showFilament) paintFilament(event.currentTarget, overlay.current, color); }} />
    {showFilament && <canvas ref={overlay} hidden />}
  </div></div>;
}
