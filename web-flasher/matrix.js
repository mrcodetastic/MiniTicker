/**
 * Authentic 64x8 MAX7219 LED dot-matrix renderer for the MiniTicker Web Flasher.
 * Uses a compact 5x7 uppercase bitmap font and supports an optional bottom-row
 * progress bar (row 7), mirroring the real MiniTicker OTA / Pomodoro display.
 */

const COLS = 64;
const ROWS = 8;

// 5-column x 7-row bitmap glyphs (each byte is a column, bit 0 = top row)
const FONT_5X7 = {
  " ": [0x00, 0x00, 0x00],
  "!": [0x5f],
  "%": [0x23, 0x13, 0x08, 0x64, 0x62],
  "-": [0x08, 0x08, 0x08, 0x08],
  ".": [0x40],
  "/": [0x20, 0x10, 0x08, 0x04, 0x02],
  ":": [0x24],
  "0": [0x3e, 0x51, 0x49, 0x45, 0x3e],
  "1": [0x00, 0x42, 0x7f, 0x40, 0x00],
  "2": [0x42, 0x61, 0x51, 0x49, 0x46],
  "3": [0x21, 0x41, 0x45, 0x4b, 0x31],
  "4": [0x18, 0x14, 0x12, 0x7f, 0x10],
  "5": [0x27, 0x45, 0x45, 0x45, 0x39],
  "6": [0x3c, 0x4a, 0x49, 0x49, 0x30],
  "7": [0x01, 0x71, 0x09, 0x05, 0x03],
  "8": [0x36, 0x49, 0x49, 0x49, 0x36],
  "9": [0x06, 0x49, 0x49, 0x29, 0x1e],
  "A": [0x7e, 0x11, 0x11, 0x11, 0x7e],
  "B": [0x7f, 0x49, 0x49, 0x49, 0x36],
  "C": [0x3e, 0x41, 0x41, 0x41, 0x22],
  "D": [0x7f, 0x41, 0x41, 0x22, 0x1c],
  "E": [0x7f, 0x49, 0x49, 0x49, 0x41],
  "F": [0x7f, 0x09, 0x09, 0x09, 0x01],
  "G": [0x3e, 0x41, 0x49, 0x49, 0x7a],
  "H": [0x7f, 0x08, 0x08, 0x08, 0x7f],
  "I": [0x41, 0x7f, 0x41],
  "J": [0x20, 0x40, 0x41, 0x3f, 0x01],
  "K": [0x7f, 0x08, 0x14, 0x22, 0x41],
  "L": [0x7f, 0x40, 0x40, 0x40, 0x40],
  "M": [0x7f, 0x02, 0x0c, 0x02, 0x7f],
  "N": [0x7f, 0x04, 0x08, 0x10, 0x7f],
  "O": [0x3e, 0x41, 0x41, 0x41, 0x3e],
  "P": [0x7f, 0x09, 0x09, 0x09, 0x06],
  "Q": [0x3e, 0x41, 0x51, 0x21, 0x5e],
  "R": [0x7f, 0x09, 0x19, 0x29, 0x46],
  "S": [0x46, 0x49, 0x49, 0x49, 0x31],
  "T": [0x01, 0x01, 0x7f, 0x01, 0x01],
  "U": [0x3f, 0x40, 0x40, 0x40, 0x3f],
  "V": [0x1f, 0x20, 0x40, 0x20, 0x1f],
  "W": [0x3f, 0x40, 0x38, 0x40, 0x3f],
  "X": [0x63, 0x14, 0x08, 0x14, 0x63],
  "Y": [0x07, 0x08, 0x70, 0x08, 0x07],
  "Z": [0x61, 0x51, 0x49, 0x45, 0x43],
};

export class LedMatrixDisplay {
  /**
   * @param {HTMLCanvasElement} canvas
   */
  constructor(canvas) {
    this.canvas = canvas;
    this.ctx = canvas.getContext("2d");
    this.grid = new Uint8Array(COLS * ROWS);
    this.ledColor = "#ff3b30";
    this.ledGlow = "rgba(255, 59, 48, 0.55)";
    this.offColor = "#1a1314";
    this.drawText("MINITICKER", null);
  }

  /**
   * Render centered text on rows 0..6, with optional 0..1 progress bar on row 7.
   * @param {string} text
   * @param {number | null} progressFraction - 0..1 or null to hide bar
   * @param {"led" | "success" | "warn" | "error"} [tone="led"]
   */
  drawText(text, progressFraction = null, tone = "led") {
    this.grid.fill(0);

    if (tone === "success") {
      this.ledColor = "#22c55e";
      this.ledGlow = "rgba(34, 197, 94, 0.5)";
      this.offColor = "#111a14";
    } else if (tone === "warn") {
      this.ledColor = "#f59e0b";
      this.ledGlow = "rgba(245, 158, 11, 0.5)";
      this.offColor = "#1c170f";
    } else if (tone === "error") {
      this.ledColor = "#ef4444";
      this.ledGlow = "rgba(239, 68, 68, 0.55)";
      this.offColor = "#1d1112";
    } else {
      this.ledColor = "#ff3b30";
      this.ledGlow = "rgba(255, 59, 48, 0.55)";
      this.offColor = "#1a1314";
    }

    const upper = String(text || "").toUpperCase();
    const columns = [];
    for (let i = 0; i < upper.length; i++) {
      const glyph = FONT_5X7[upper[i]] || FONT_5X7[" "];
      for (const colBits of glyph) {
        columns.push(colBits);
      }
      if (i < upper.length - 1) {
        columns.push(0x00); // 1-px character kerning
      }
    }

    const startX = Math.max(0, Math.floor((COLS - columns.length) / 2));
    const rowOffset = progressFraction !== null ? 0 : 1;

    for (let i = 0; i < columns.length && startX + i < COLS; i++) {
      const colBits = columns[i];
      for (let r = 0; r < 7; r++) {
        if ((colBits >> r) & 1) {
          const y = r + rowOffset;
          if (y < ROWS) {
            this.grid[y * COLS + (startX + i)] = 1;
          }
        }
      }
    }

    if (progressFraction !== null && Number.isFinite(progressFraction)) {
      const litCols = Math.max(0, Math.min(COLS, Math.round(progressFraction * COLS)));
      for (let x = 0; x < litCols; x++) {
        this.grid[7 * COLS + x] = 1;
      }
    }

    this.render();
  }

  render() {
    const ctx = this.ctx;
    const w = this.canvas.width;
    const h = this.canvas.height;
    const cellW = w / COLS;
    const cellH = h / ROWS;
    const radius = Math.min(cellW, cellH) * 0.34;

    ctx.clearRect(0, 0, w, h);
    ctx.fillStyle = "#050608";
    ctx.fillRect(0, 0, w, h);

    // Subtle 8x8 module dividers
    ctx.strokeStyle = "rgba(255, 255, 255, 0.03)";
    ctx.lineWidth = 1;
    for (let m = 1; m < 8; m++) {
      const x = Math.round(m * 8 * cellW) + 0.5;
      ctx.beginPath();
      ctx.moveTo(x, 0);
      ctx.lineTo(x, h);
      ctx.stroke();
    }

    for (let y = 0; y < ROWS; y++) {
      for (let x = 0; x < COLS; x++) {
        const cx = (x + 0.5) * cellW;
        const cy = (y + 0.5) * cellH;
        const on = this.grid[y * COLS + x] === 1;

        ctx.beginPath();
        ctx.arc(cx, cy, radius, 0, Math.PI * 2);
        if (on) {
          ctx.shadowColor = this.ledGlow;
          ctx.shadowBlur = 7;
          ctx.fillStyle = this.ledColor;
          ctx.fill();
          ctx.shadowBlur = 0;
        } else {
          ctx.fillStyle = this.offColor;
          ctx.fill();
        }
      }
    }
  }
}
