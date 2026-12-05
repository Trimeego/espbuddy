# Project Handoff Specification: "Pebble & Duckling" ESP32 Desktop Companion

## 1. Project Overview
A 3D-printable, modular desktop companion enclosure designed around an **87mm × 87mm × 12.5mm** square ESP32 display module. The aesthetic combines the organic, rounded "pebble/duckling" main body with a standardized **D-shaped press-fit ankle joint** system, allowing the user to swap between two distinct sets of footwear without tools:
1. **Palmate Duck Feet** (webbed flippers)
2. **Chonky High-Top Sneakers**

---

## 2. Target Hardware & Clearances
* **ESP32 Display Module Outer Dimensions:** `87.0mm (W) × 87.0mm (H) × 12.5mm (D)`
* **FDM XY Print Clearance:** `+0.35mm` per side (`87.7mm × 87.7mm` internal pocket) to account for standard 0.4mm nozzle extrusion swell.
* **Viewing Window Aperture:** `74.0mm × 74.0mm` centered (adjust ±2mm depending on exact active LCD bezel), retaining a `~6.5mm` perimeter lip to capture the front glass/PCB.
* **Ergonomic Pitch:** **15° backward tilt** built directly into the ankle peg geometry so the screen faces upward toward a seated user while keeping the footwear soles flat on the desk.

---

## 3. Bill of Materials (Printable Parts)
To print cleanly with **zero or minimal supports** and allow multi-color swaps without an AMS/MMU, the assembly is split into **6 individual STL/STEP bodies**:

| Part ID | Component Name | Qty | Recommended Orientation | Color / Aesthetic Note |
| :--- | :--- | :--- | :--- | :--- |
| **01** | Front Pebble Bezel | 1 | Face-down on build plate | Mint Green / Pastel |
| **02** | Rear Pebble Backplate | 1 | Back-down on build plate | Mint Green / Pastel |
| **03L/R** | Palmate Duck Foot (Left & Right) | 2 | Sole-down on build plate | Warm Yellow |
| **04L/R** | Chonky Sneaker (Left & Right) | 2 | Sole-down on build plate | Navy/White or Accent |

*(Optional Multi-Part Sneakers: Split the sneaker sole at `Z = 5.0mm` or use a filament pause at `Z = 5.0mm` and `Z = 18.0mm` for crisp white soles and toe caps).*

---

## 4. Detailed Component Specifications

### A. Main Body ("The Duck Body" — Parts 01 & 02)
* **Outer Silhouette:** Softened squircle ("pebble") profile.
  * **Base Width:** `104mm` tapering gently to `96mm` at the crown.
  * **Total Height:** `102mm` (excluding ankle pegs).
  * **Total Depth:** `28mm` (`16mm` Front Bezel + `12mm` Rear Backplate).
  * **Edge Fillets:** `8.0mm` continuous variable fillet around the front perimeter; `10.0mm` fillet around the rear perimeter for a plump, organic feel.
* **Two-Piece Split & Joinery:**
  * Split vertically along the mid-plane (`Z = 16mm` from front face).
  * **Light-Tight Seam:** `1.5mm` deep × `1.2mm` wide stepped perimeter lip between front and rear halves to prevent backlight bleed.
  * **Fasteners:** Four internal corner bosses accepting **M2.5 × 4mm brass heat-set inserts** (or `2.4mm` pilot holes for self-tapping M2.5 × 8mm screws) accessed from the rear backplate.
* **Cable Routing & Thermal Management:**
  * **USB-C Pass-Through:** `14.0mm (W) × 8.5mm (H)` pill-shaped cutout centered at the bottom rear seam (positioned between the two ankle pegs so the cable exits cleanly out the back). Include an internal `3.0mm` S-bend strain-relief rib inside the rear cavity.
  * **Ventilation:** Four `2.5mm × 12mm` vertical slots near the top rear curve for passive heat dissipation.

---

### B. Universal Press-Fit Ankle Interface (Critical Tolerance Spec)
Both footwear sets share an identical female socket that mates onto the male pegs protruding from the bottom of the Front Bezel/Rear Backplate assembly.

* **Stance Geometry:**
  * **Center-to-Center Peg Spacing:** `48.0mm` (`±24.0mm` from vertical centerline).
  * **Peg Angle:** Angled **15° forward** relative to the body's vertical axis (so when the pegs sit vertically in the shoes, the body leans **15° backward**).
  * **Toe-Out Angle:** Each socket is rotated **10° outward** (`±10°` V-stance) for a natural, cute waddle posture.
* **D-Shaft Peg & Socket Dimensions:**
  * **Male Peg (on Body):** Cylindrical shaft (`Ø 11.0mm`, length `10.0mm`) with a `1.5mm` flat chord cut along the rear face (creating a **D-profile** `9.5mm` deep × `11.0mm` wide) to prevent rotational twisting. Add a `1.0mm × 45°` lead-in chamfer at the tip.
  * **Female Socket (in Footwear):** `11.4mm` diameter × `9.9mm` deep D-profile cavity (`10.2mm` deep blind hole), providing a **`0.20mm` radial friction clearance** (`0.40mm` diametral).
  * **Retention Rib:** Add two subtle `0.15mm` high × `1.0mm` wide vertical crush ribs along the curved walls of the female socket so the press-fit stays snug even after dozens of shoe swaps.

---

### C. Footwear Set 1: Palmate Duck Feet (Parts 03L & 03R)
* **Footprint:** `44mm (W) × 56mm (L) × 16mm (H)` per foot.
* **Ankle Collar:** `16mm` outer diameter raised cuff (`6mm` tall) blending smoothly via a `3mm` fillet into the webbed foot blade.
* **Webbed Blade Geometry:**
  * Three rounded toes (`11mm` radius tips) connected by concave `4mm` webbed arcs.
  * **Center of Gravity Offset:** Ankle socket positioned `18mm` forward of the rear heel edge and `38mm` behind the center toe tip for rock-solid forward and backward stability.

---

### D. Footwear Set 2: Chonky Sneakers (Parts 04L & 04R)
* **Footprint:** `38mm (W) × 62mm (L) × 26mm (H)` per shoe.
* **Center of Gravity Offset:** Ankle cuff centered `20mm` forward of the heel and `42mm` behind the toe cap—counteracting the 15° backward body tilt so the unit cannot tip over when pressing the screen or tugging the USB cable.
* **Sculpted Details (Print-Friendly):**
  * **Midsole Groove:** `0.6mm` deep × `1.2mm` wide perimeter channel at `Z = 5.0mm` from the sole.
  * **Toe Cap:** Smooth domed front cap with a `0.5mm` raised welt seam.
  * **Laces & Tongue:** Three `2.2mm` cylindrical "lace" bars recessed across the vamp below a `3mm` raised rounded tongue.

---

## 5. Recommended 3D Printing Parameters (FDM)
* **Material:** Matte PLA or PETG (Matte PLA hides layer lines exceptionally well on the curved pebble body and sneakers).
* **Nozzle / Layer Height:** `0.4mm` nozzle; `0.16mm` layer height (enable **Adaptive/Variable Layer Height** on the front bezel dome and sneaker toe caps).
* **Wall Loops:** `3 perimeters` (`1.2mm` wall thickness) for strong D-pegs and crush-rib sockets.
* **Infill:**
  * **Body (Parts 01 & 02):** `15% Gyroid`
  * **Footwear (Parts 03 & 04):** `35%–40% Gyroid` (adds low-center-of-gravity ballast so the companion feels substantial and resists sliding on smooth desks).
* **Supports:** **None required** when printed in the recommended orientations (the 15° ankle peg overhang is well within standard 45° FDM bridging limits).