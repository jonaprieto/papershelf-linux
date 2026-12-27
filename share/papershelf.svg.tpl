<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512">
  <title>PaperShelf</title>
  <defs>
    <linearGradient id="main" x1="0" y1="0" x2="1" y2="1">
      <stop stop-color="{{ icon_main }}"/>
      <stop offset="1" stop-color="{{ icon_main_end }}"/>
    </linearGradient>
  </defs>
  <rect x="36" y="36" width="440" height="440" rx="100" fill="{{ icon_shadow }}" transform="translate(0 9)"/>
  <rect x="36" y="36" width="440" height="440" rx="100" fill="{{ icon_body }}" stroke="{{ icon_edge }}" stroke-width="4"/>
  <g transform="translate(256 256) scale(.6) translate(-512 -522)">
    <g fill="{{ icon_shadow }}" transform="translate(0 16)">
      <rect x="287" y="353" width="123" height="369" rx="31"/>
      <rect x="430" y="251" width="123" height="471" rx="31"/>
      <rect x="573" y="292" width="123" height="430" rx="31" transform="rotate(10 635 722)"/>
      <rect x="225" y="722" width="574" height="72" rx="36"/>
    </g>
    <rect x="287" y="353" width="123" height="369" rx="31" fill="{{ icon_paper }}" stroke="{{ icon_edge }}" stroke-width="6"/>
    <rect x="430" y="251" width="123" height="471" rx="31" fill="{{ icon_paper }}" stroke="{{ icon_edge }}" stroke-width="6"/>
    <rect x="573" y="292" width="123" height="430" rx="31" fill="url(#main)" transform="rotate(10 635 722)"/>
    <rect x="225" y="722" width="574" height="72" rx="36" fill="{{ icon_edge }}"/>
  </g>
</svg>
