# Tu test khong can gui log tay — Wokwi headless + self-hosted runner

Muc dich: moi lan push code, may chu tu build + chay sim Wokwi 60 giay,
ghi log + chup man hinh, luu lam artifact tren trang Actions. Muse doc
duoc truc tiep qua GitHub API, khong can Bach gui anh/log tay nua.

## Phat hien quan trong (tra cuu 27/11/2026)

`wokwi-cli` chay headless duoc, co `--serial-log-file`, `--screenshot-part`,
`--timeout`, `--expect-text` (docs.wokwi.com/wokwi-ci/cli-usage). Va
**mo phong Wokwi chay tren server cua Wokwi, khong chay tren may chay
workflow** — nen job sim-test chay tren `ubuntu-latest` (cloud) la du,
may Windows cua Bach khong can bat. May self-hosted chi co gia tri khi
test tool Windows that (Taskbar Widget, AutoClickTool, ScreenShotTool...)
can phan cung / driver / Defender that — xem muc 3.

## 1. Tao Wokwi CLI token + secret (Bach lam, 2 phut)

Token nay la cua tai khoan Wokwi cua Bach, Muse khong tao ho duoc.

1. Vao https://wokwi.com/dashboard/ci (dang nhap Wokwi) > tao token moi,
   copy token (chi hien 1 lan).
2. Repo `btanh258/DeskBuddy` > Settings > Secrets and variables >
   Actions > New repository secret:
   - Name: `WOKWI_CLI_TOKEN`
   - Secret: dan token vua copy > Add secret.
3. Khong bao gio commit token vao repo, khong gui qua chat.

## 2. Dua workflow sim-test len repo

File da co san o local: `.github/workflows/sim-test.yml`.
Nhung GitHub dang tam dung + Contents API chan file `.github/workflows/*`
(403) nen khong day qua API duoc. 1 trong 2 cach:

- **Cach A (khi nao Bach cho push lai):** day code v0.3.14 kem file nay
  len repo nhu binh thuong, workflow tu chay o lan push sau do.
- **Cach B (lam ngay):** mo repo tren web GitHub > Add file > Create new
  file > ten file `.github/workflows/sim-test.yml` > copy toan bo noi
  dung file local vao > Commit. Xong vao tab Actions > chon "Sim test" >
  Run workflow de chay thu lan dau.

Workflow chay khi: push doi code (`src/`, `include/`, `platformio.ini`,
`diagram.json`, `wokwi.toml`, `tools/`) hoac bam Run workflow tay.
Sim chay bang `diagram-ci.json` (ban sao cua `diagram.json` nhung bo day
loa): wokwi-cli kiem tra so do chat hon VS Code — part CYD khong co chan
GPIO 26 nen day loa `esp:26` bi bao invalid-pin, sim khong chay duoc
(Sim test #17). Loa khong can cho test headless; sim tren VS Code van
dung `diagram.json` goc. Luu y phu: day loa khong co chan that trong sim
cung giai thich vi sao tieng "chip" khoi dong khong nghe duoc trong sim
o v0.3.14 — day noi toi chan khong ton tai nen coi chua bao gio keu
trong mo phong, khong phai do LEDC hay bit-bang.

Doc ket qua o dau:
- Tab Actions > lan chay "Sim test" > xem log step "Check log"
  (tom tat flush) hoac tai artifact `sim-<sha>` (gom `sim-serial.log`
  day du + `screenshot.png` chup man hinh luc 25 giay).
- PASS = log co `uiTick done` (LVGL ve xong 1 khung, flush #1..#10).
  FAIL = het 60 giay van khong co dong do — log van duoc upload de doc.

## 3. Self-hosted runner tren may Windows cua Bach (cho tool Windows)

Chi can khi muon test tool Windows that tren may that. Runner khong mo
port, no tu noi ra GitHub; may phai bat + runner dang chay thi job moi
chay (neu tat thi job cho doi).

1. Repo > Settings > Actions > Runners > New self-hosted runner >
   chon **Windows** > **x64**.
2. GitHub hien 3 lenh PowerShell (co token rieng, chi dung 1 lan):
   download + giai nen vao thu muc, vi du `C:\actions-runner`, roi
   `.\config.cmd --url https://github.com/btanh258/<repo> --token <token>`.
   Tra loi: nhom runner de mac dinh, ten de mac dinh, label them
   `windows` neu hoi.
3. Chay thu: `.\run.cmd` (chay tay, tat cua so la dung). Muon chay nen
   khi khoi dong may: chay `.\config.cmd` lai voi tham so chay service
   theo huong dan tren trang do, hoac chay `.\run.cmd` moi lan can test.
4. Kiem tra: trang Runners hien runner mau xanh "Idle" la xong.
5. Dung trong workflow: `runs-on: [self-hosted, Windows, X64]`
   (thay cho `ubuntu-latest`). Luu y: job Windows can Python + PlatformIO
   (neu test Desk Buddy) hoac .NET/Python tuy tool; cai 1 lan tren may.

Bao mat: runner chay bang quyen user dang nhap, job CI co the chay lenh
tren may do. Chi gan runner vao repo cua minh, khong gan vao repo public
cua nguoi khac; neu khong dung nua thi vao trang Runners > Remove.
