# MiniRV-OS Web Terminal

Vue renders an xterm.js terminal and forwards its `onData` events unchanged to
the Host Bridge. It never reads or writes `fs.img` and contains no Shell command
implementation.

```sh
cd web
npm install
npm run dev
```

Open `http://127.0.0.1:5173`. The default bridge URL is
`ws://<browser-host>:8080/ws`; override it with `VITE_BRIDGE_URL` when needed.
