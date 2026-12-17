const paths = {
  damage: "m2 10 6-6m-3 7-3 1 1-3m3-3 5-5 0 3-3 3",
  speed: "M1 8h4m-3 2h4m1-8-4 5h4l-1 4 5-6H7z",
  range: "M4 1H1v3m7-3h3v3m0 4v3H8m-4 0H1V8m5-4v4M4 6h4",
  move: "m1 3 3 3-3 3m4-6 3 3-3 3m4-6 3 3-3 3",
  plating: "m6 1 4.5 2v3c0 2.2-2 3.8-4.5 5C3.5 9.8 1.5 8.2 1.5 6V3zM4 5h4M4 7h4",
  firewall: "M1.5 2.5h9v7h-9zm0 3.5h9M4 2.5V6m4 0v3.5",
  shop: "M2 4h8l1 7H1zm2 0V3a2 2 0 0 1 4 0v1",
  menu: "M1.5 3h9m-9 3h9m-9 3h9",
  map: "M6 1v3m0 4v3M1 6h3m4 0h3M3 3h6v6H3z",
  node: "m2 10 2-2V5l2-3 2 3v3l2 2z",
  gate: "M1.5 10V3h9v7m-6 0V5.5h3V10",
  core: "m6 1 4 3v4l-4 3-4-3V4zm0 2.5 2 2.5-2 2.5L4 6z",
  lock: "M3 5h6v5H3zm1 0V3.5a2 2 0 0 1 4 0V5",
  flag: "M2 11V1m0 1h8L8 5l2 3H2",
  script: "m4 3-3 3 3 3m4-6 3 3-3 3m-1-8L5 11",
  close: "m3 3 6 6m0-6-6 6",
};

export function icon(name: keyof typeof paths): SVGSVGElement {
  const ns = "http://www.w3.org/2000/svg";
  const svg = document.createElementNS(ns, "svg");
  svg.setAttribute("viewBox", "0 0 12 12");
  svg.setAttribute("aria-hidden", "true");
  const path = document.createElementNS(ns, "path");
  path.setAttribute("d", paths[name]);
  path.setAttribute("fill", "none");
  path.setAttribute("stroke", "currentColor");
  path.setAttribute("stroke-width", "1.15");
  path.setAttribute("stroke-linecap", "round");
  path.setAttribute("stroke-linejoin", "round");
  svg.appendChild(path);
  return svg;
}
