// Parametric first-pass enclosure for the MoorSensor station.
// Set part_to_render to one of the listed parts to export it separately.

/* [Ansicht und Export] */
part_to_render = "assembly"; // [assembly:Assembly, soil_chamber:Soil chamber, sensor_post_test:Sensor post roof test, ground_ring:Ground ring, sensor_tray:Chamber sensor tray, vent_plug:Venting plug, cable_grommet:Cable grommet (TPU), top_grommet:Top cable grommet (TPU), chamber_gasket:Chamber gasket (TPU), body_gasket:Tube gasket (TPU), top_gasket:Top cap gasket (TPU), display_gasket:Display gasket (TPU), hinge_pin:Printed hinge pin, electronics_shell:Electronics shell, board_tray:Board tray, rear_saddle:Rear U-bolt saddle, display_pod:Display pod, display_backplate:Display backplate and adapter, display_lid:Display lid, top_cap:Electronics top cap, sensor_hood:Exterior sensor hood, gps_radome:GPS radome, soil_probe_guide:Soil probe guide]
print_orientation = true;
display_lid_open_angle = 0; // [0:5:110]
soil_chamber_vent_open = false;
show_hardware_keepouts = true;
show_soil_chamber = true;
show_ground_ring = true;
show_sensor_tray = true;
show_gaskets = true;
show_electronics_shell = true;
show_board_tray = true;
show_rear_saddle = true;
show_top_cap = true;
show_sensor_hood = true;
show_gps_radome = true;
show_display_pod = true;
show_display_backplate = true;
show_display_lid = true;

/* [Drucker und gemeinsame Passungen] */
render_circle_segments = 72; // [24:12:240]

// Printer and general fit
print_bed_size_xy = 250;
print_build_height = 250;
print_fit_clearance = 0.45;
print_default_wall_thickness = 3.0;
print_material = "ASA"; // ASA or PETG; validate outdoor suitability separately.

/* [Messhaube - Soil Chamber] */
soil_chamber_inner_diameter = 180;
soil_chamber_wall_thickness = 3;
soil_chamber_height = 90;
soil_chamber_roof_thickness = 3;
soil_chamber_flange_diameter = 220;
soil_chamber_flange_height = 4;
soil_chamber_mount_bolt_radius = 104;
soil_chamber_mount_hole_diameter = 4.5;

/* [Bodenring - Ground Ring] */
ground_ring_insert_depth = 35;
ground_ring_spigot_height = 8;

/* [Kammerdichtung - Chamber Gasket] */
chamber_gasket_center_diameter = 194;
chamber_gasket_width = 2.4;
ground_ring_gasket_groove_depth = 1.2;
chamber_gasket_height = 1.8;

/* [Messhaube - Lueftung] */
soil_chamber_vent_offset_x = 65;
soil_chamber_vent_diameter = 18;

/* [Sensortraeger - Sensor Tray] */
sensor_tray_width = 86;
sensor_tray_depth = 34;
sensor_tray_thickness = 3;

/* [Messhaube - Sensorstuetzen] */
soil_chamber_sensor_post_offset_x = 35;
soil_chamber_sensor_post_height = 12;
soil_chamber_sensor_post_diameter = 10;
soil_chamber_sensor_post_base_diameter = 16;
soil_chamber_sensor_post_base_height = 5;
soil_chamber_sensor_post_pilot_diameter = 2.8;
soil_chamber_sensor_post_pilot_depth = 10;

/* [Elektronikrohr - Befestigung und Dichtung] */
electronics_shell_mount_bolt_radius = 36;
electronics_shell_gasket_center_diameter = 61;
electronics_shell_gasket_width = 1.6;
electronics_shell_gasket_groove_depth = 0.8;
electronics_shell_gasket_height = 1.2;

/* [Display-Rueckplatte - Display Backplate] */
display_backplate_cable_offset_z = -16;
display_backplate_mount_offsets_z = [-28, -4];
display_backplate_mount_offset_x = 13;
display_backplate_adapter_width = 40;
display_backplate_adapter_height = 40;
display_backplate_washer_pad_height = 1;

/* [Displaydichtung - Display Gasket] */
display_gasket_thickness = 0.6;

/* [Kabeltuelle - Cable Grommet] */
cable_grommet_wall_height = 6;
cable_grommet_cable_diameter = 4;

// LILYGO T-SIM7080G-S3 overall envelope from the supplied CAD metadata.
/* [Hardware - Hauptplatine] */
hardware_main_board_width = 36.96;
hardware_main_board_depth = 22.86;
hardware_main_board_height = 110.61;

// Electronics tube. The 58 mm bore clears the board's diagonal with room for wiring.
/* [Elektronikrohr - Electronics Shell] */
electronics_shell_outer_diameter = 64;
electronics_shell_height = 145;
electronics_shell_floor_thickness = 3;
electronics_shell_flange_diameter = 80;
electronics_shell_flange_height = 4;

/* [Elektronikdeckel - Top Cap] */
top_cap_thickness = 3;
top_cap_mount_offset_x = 38;
top_cap_mount_boss_diameter = 10;
top_cap_mount_pilot_diameter = 2.8;
top_cap_mount_hole_diameter = 3.4;
top_cap_hood_boss_diameter = 10;
top_cap_hood_boss_depth = 8;

/* [Elektronikrohr - Kabeldurchlass] */
electronics_shell_cable_hole_diameter = 8;

// Removable internal board carrier; board fastening pattern remains generic.
/* [Platinentraeger - Board Tray] */
board_tray_rail_width = 3.2;
board_tray_base_thickness = 3;
board_tray_gusset_height = 8;
board_tray_gusset_width = 3;

// Rear U-bolt saddle. Supplied sketch: M6 threaded legs, 5.2 mm shank,
// A=23 mm, B=29 mm, H=40 mm, L1=16 mm. Slots tolerate drawing/fit variation.
/* [Mastaufnahme - Rear Saddle] */
rear_saddle_ubolt_thread_diameter = 6;
rear_saddle_ubolt_shank_diameter = 5.2;
rear_saddle_ubolt_hole_diameter = 6.8;
rear_saddle_ubolt_sketch_inner_width = 23;
rear_saddle_ubolt_sketch_outer_width = 29;
rear_saddle_ubolt_center_spacing = 24;
rear_saddle_slot_length = 18;
rear_saddle_ubolt_pair_spacing_z = 56;
rear_saddle_height = 90;
rear_saddle_thickness = 5;
rear_saddle_fit_clearance = 0.5;
rear_saddle_pad_width = 52;
rear_saddle_pad_height = 18;
rear_saddle_pad_extension = 1;

// Display module (Waveshare SKU 29318). Display is landscape; lid is opaque
// and must be opened to view/use the touch panel.
/* [Hardware - Displaymodul] */
hardware_display_module_width = 92.44;
hardware_display_module_height = 61.00;
hardware_display_pcb_width = 83.44;
hardware_display_pcb_height = 55.16;
hardware_display_depth = 10.31;
hardware_display_active_width = 73.44;
hardware_display_active_height = 48.96;
hardware_display_hole_diameter = 3.0;
hardware_display_hole_inset = 4.8;

/* [Displaygehaeuse - Display Pod] */
display_pod_width = 112;
display_pod_height = 80;
display_pod_depth = 26;
display_pod_window_width = 75.5;
display_pod_window_height = 50.5;
display_pod_hinge_knuckle_length = 18;
display_pod_frame_bolt_offset_x = 51;
display_pod_frame_bolt_offset_z = 35;
display_pod_frame_boss_diameter = 10;
display_pod_frame_pilot_diameter = 2.8;
display_pod_frame_pilot_depth = 10;

/* [Displayklappe - Display Lid] */
display_lid_thickness = 2.8;
display_lid_hinge_hole_diameter = 2.2;
display_lid_hinge_barrel_diameter = 5.8;
display_lid_hinge_knuckle_length = 30;

// Vented air-sensor hood. Breakout dimensions are approximate and editable.
/* [Aussenhaube - Sensor Hood] */
sensor_hood_wall_thickness = 2.8;
sensor_hood_height = 39;
sensor_hood_roof_thickness = 2.4;
sensor_hood_roof_overhang = 6;
sensor_hood_louver_width = 13;
sensor_hood_louver_height = 3;
sensor_hood_louver_rows = 3;
sensor_hood_louver_count = 8;

/* [Hardware - BME280 und SCD41] */
hardware_bme280_board_width = 13;
hardware_bme280_board_depth = 10;
hardware_bme280_board_height = 3.5;
hardware_scd41_board_width = 22;
hardware_scd41_board_depth = 13;
hardware_scd41_board_height = 8;

// GNSS patch antenna from the supplied drawing: 27 x 27 x 6.7 mm.
/* [Hardware - GPS-Antenne] */
hardware_gps_patch_width = 27;
hardware_gps_patch_depth = 27;
hardware_gps_patch_height = 6.7;

/* [Antennenhaube - GPS Radome] */
gps_radome_wall_thickness = 2;
gps_radome_roof_thickness = 1.6;
gps_radome_flange_diameter = 48;
gps_radome_flange_height = 2.4;
gps_radome_entry_clearance = 0.8;

// LTE flex antenna from user dimensions; show as a keepout, not a printed part.
/* [Hardware - LTE-Antenne] */
hardware_lte_antenna_length = 110;
hardware_lte_antenna_width = 20;
hardware_lte_antenna_thickness = 0.2;
// Capacitive soil probe drawing gives 98 x 23 mm; thickness is estimated.
/* [Hardware - Bodenfeuchtefuehler] */
hardware_soil_probe_length = 98;
hardware_soil_probe_width = 23;
hardware_soil_probe_thickness = 2.0;

/* [Bodenfuehlerfuehrung - Soil Probe Guide] */
soil_probe_guide_fit_clearance = 0.6;
soil_probe_guide_height = 9;

// Waterproof DS18B20 and LIS3DH are estimates until exact variants are known.
/* [Hardware - DS18B20 und LIS3DH] */
hardware_ds18b20_probe_diameter = 6;
hardware_ds18b20_probe_length = 50;
hardware_ds18b20_cable_diameter = 4;
hardware_lis3dh_board_width = 25;
hardware_lis3dh_board_depth = 20;
hardware_lis3dh_board_height = 4;

/* [Hidden] */
clearance_check = "";
clearance_check_angle = 0;
$fn = render_circle_segments;
soil_chamber_outer_diameter = soil_chamber_inner_diameter + 2 * soil_chamber_wall_thickness;
ground_ring_outer_diameter = soil_chamber_inner_diameter - 2 * print_fit_clearance;
ground_ring_inner_diameter = ground_ring_outer_diameter - 2 * soil_chamber_wall_thickness;
sensor_tray_mount_height = soil_chamber_height - soil_chamber_roof_thickness - soil_chamber_sensor_post_height - sensor_tray_thickness;
electronics_shell_mount_height = soil_chamber_height;
electronics_shell_wall_thickness = print_default_wall_thickness;
electronics_shell_inner_diameter = electronics_shell_outer_diameter - 2 * electronics_shell_wall_thickness;
board_tray_height = hardware_main_board_height + 6;
board_tray_rail_depth = hardware_main_board_depth + 2 * print_fit_clearance;
board_tray_rail_offset_x = hardware_main_board_width / 2 + print_fit_clearance + board_tray_rail_width / 2;
rear_saddle_slot_width = rear_saddle_ubolt_hole_diameter;
display_pod_mount_height = electronics_shell_height - 4;
display_pod_mount_offset_y = -(electronics_shell_outer_diameter / 2 + display_pod_depth / 2 + 6);
sensor_hood_inner_diameter = electronics_shell_outer_diameter + 0.5;
sensor_hood_outer_diameter = sensor_hood_inner_diameter + 2 * sensor_hood_wall_thickness;
gps_radome_inner_width = hardware_gps_patch_width + 2;
gps_radome_inner_depth = hardware_gps_patch_depth + 2;
gps_radome_inner_height = hardware_gps_patch_height + 1.5;
gps_radome_outer_width = gps_radome_inner_width + 2 * gps_radome_wall_thickness;
gps_radome_outer_depth = gps_radome_inner_depth + 2 * gps_radome_wall_thickness;
gps_radome_height = gps_radome_inner_height + gps_radome_roof_thickness;
soil_probe_guide_inner_width = hardware_soil_probe_width + 2 * soil_probe_guide_fit_clearance;
soil_probe_guide_inner_depth = hardware_soil_probe_thickness + 2 * soil_probe_guide_fit_clearance;
electronics_shell_legacy_cable_hole_spacing = 17;

function tube_inner_d() = electronics_shell_outer_diameter - 2 * electronics_shell_wall_thickness;

assert(soil_chamber_flange_diameter <= print_bed_size_xy && soil_chamber_height <= print_build_height);
assert(soil_chamber_inner_diameter > electronics_shell_outer_diameter + 2 * soil_chamber_wall_thickness);
assert(soil_chamber_vent_offset_x + soil_chamber_vent_diameter / 2 < soil_chamber_inner_diameter / 2);
assert(soil_chamber_vent_offset_x - soil_chamber_vent_diameter / 2 > electronics_shell_outer_diameter / 2);
assert(ground_ring_spigot_height < sensor_tray_mount_height);
assert(sensor_tray_mount_height > ground_ring_spigot_height && soil_chamber_roof_thickness > electronics_shell_gasket_groove_depth);
assert(electronics_shell_gasket_center_diameter / 2 - electronics_shell_gasket_width / 2 > electronics_shell_inner_diameter / 2);
assert(electronics_shell_gasket_center_diameter / 2 + electronics_shell_gasket_width / 2 < electronics_shell_outer_diameter / 2);
assert(cable_grommet_wall_height > 0 && cable_grommet_cable_diameter > 0 && cable_grommet_cable_diameter < electronics_shell_cable_hole_diameter - 1);
assert(top_cap_mount_offset_x - top_cap_mount_boss_diameter / 2 > electronics_shell_gasket_center_diameter / 2 + electronics_shell_gasket_width / 2);
assert((top_cap_mount_boss_diameter - top_cap_mount_pilot_diameter) / 2 >= print_default_wall_thickness);
assert(electronics_shell_mount_bolt_radius - 3.5 > electronics_shell_outer_diameter / 2);
assert(electronics_shell_mount_bolt_radius + 3.5 < electronics_shell_flange_diameter / 2,
       str("Elektronikrohr: electronics_shell_flange_diameter=", electronics_shell_flange_diameter,
           " ist zu klein fuer electronics_shell_mount_bolt_radius=", electronics_shell_mount_bolt_radius,
           ". Flanschdurchmesser muss groesser als ", 2 * (electronics_shell_mount_bolt_radius + 3.5), " mm sein."));
assert(electronics_shell_mount_bolt_radius - 1.7 > electronics_shell_gasket_center_diameter / 2 + electronics_shell_gasket_width / 2);
assert(electronics_shell_flange_diameter / 2 < soil_chamber_vent_offset_x - soil_chamber_vent_diameter / 2);
assert(soil_chamber_sensor_post_pilot_diameter > 0 &&
       soil_chamber_sensor_post_diameter > soil_chamber_sensor_post_pilot_diameter);
assert(soil_chamber_sensor_post_pilot_depth > 0 &&
       soil_chamber_sensor_post_pilot_depth < soil_chamber_sensor_post_height,
       "Messhaube: Sensorstuetzen-Bohrtiefe muss kleiner als die Stuetze sein; Dach nicht durchbohren.");
assert(soil_chamber_sensor_post_base_diameter >= soil_chamber_sensor_post_diameter);
assert(soil_chamber_sensor_post_base_height > 0 && soil_chamber_sensor_post_base_height < soil_chamber_sensor_post_height);
assert(board_tray_base_thickness > 0 && board_tray_base_thickness <= 3,
    "Platinentraeger: Basis darf die Platinen-Unterkante bei 3 mm nicht ueberschreiten.");
assert(board_tray_gusset_height > board_tray_base_thickness && board_tray_gusset_width > 0);
assert(sqrt(pow(board_tray_rail_offset_x + board_tray_rail_width / 2 + board_tray_gusset_width + 0.3, 2) +
         pow(board_tray_rail_depth / 2, 2)) < electronics_shell_inner_diameter / 2,
    "Platinentraeger: Fussverstaerkung passt nicht in die Rohrbohrung.");
assert(display_pod_frame_pilot_diameter > 0 && display_pod_frame_pilot_depth > 0 &&
    display_pod_frame_pilot_depth < display_pod_depth);
assert(display_pod_frame_boss_diameter > display_pod_frame_pilot_diameter);
assert(display_pod_frame_bolt_offset_x + display_pod_frame_boss_diameter / 2 <= display_pod_width / 2 &&
    display_pod_frame_bolt_offset_z + display_pod_frame_boss_diameter / 2 <= display_pod_height / 2,
    "Displayrahmen: Schraubdome passen nicht in die Rahmen-Aussenmasse.");
assert(display_backplate_washer_pad_height >= 0);

module soil_chamber_sensor_post() {
    difference() {
        union() {
            cylinder(d=soil_chamber_sensor_post_diameter, h=soil_chamber_sensor_post_height + 0.2);
            translate([0, 0, soil_chamber_sensor_post_height - soil_chamber_sensor_post_base_height])
                cylinder(d1=soil_chamber_sensor_post_diameter,
                         d2=soil_chamber_sensor_post_base_diameter,
                         h=soil_chamber_sensor_post_base_height + 0.2);
        }
        translate([0, 0, -0.1])
            cylinder(d=soil_chamber_sensor_post_pilot_diameter,
                     h=soil_chamber_sensor_post_pilot_depth);
    }
}

module sensor_post_test() {
    test_width = soil_chamber_sensor_post_base_diameter + 14;
    translate([-test_width / 2, -test_width / 2, 0])
        cube([test_width, test_width, soil_chamber_roof_thickness]);
    translate([0, 0, soil_chamber_roof_thickness + soil_chamber_sensor_post_height])
        rotate([180, 0, 0]) soil_chamber_sensor_post();
}

module rounded_box(size_xyz, radius) {
    assert(min(size_xyz) > 0 && radius > 0);
    corner_radius = min(radius, min(size_xyz) / 2);
    hull() {
        for (x_side = [-1, 1], y_side = [-1, 1], z_side = [-1, 1])
            translate([x_side * (size_xyz[0] / 2 - corner_radius),
                       y_side * (size_xyz[1] / 2 - corner_radius),
                       z_side * (size_xyz[2] / 2 - corner_radius)])
                sphere(r=corner_radius);
    }
}

module rounded_panel_xz(width, height, thickness, radius) {
    assert(width >= 2 * radius && height >= 2 * radius && thickness > 0);
    rotate([90, 0, 0])
        linear_extrude(height=thickness, center=true)
            hull() {
                for (x_side = [-1, 1], z_side = [-1, 1])
                    translate([x_side * (width / 2 - radius),
                               z_side * (height / 2 - radius)])
                        circle(r=radius);
            }
}

module slot_through_y(slot_length, slot_width, depth) {
    hull() {
        for (x_offset = [-((slot_length - slot_width) / 2),
                          ((slot_length - slot_width) / 2)]) {
            translate([x_offset, 0, 0])
                rotate([90, 0, 0])
                    cylinder(d=slot_width, h=depth, center=true);
        }
    }
}

module seal_ring(diameter, width, height) {
    difference() {
        cylinder(d=diameter + width, h=height);
        translate([0, 0, -0.1])
            cylinder(d=diameter - width, h=height + 0.2);
    }
}

module flange_holes(height) {
    for (angle = [45 : 90 : 315])
        rotate([0, 0, angle])
            translate([soil_chamber_mount_bolt_radius, 0, -1])
                cylinder(d=soil_chamber_mount_hole_diameter, h=height + 2);
}

module tube_bolt_holes(height) {
    for (angle = [45 : 90 : 315])
        rotate([0, 0, angle])
            translate([electronics_shell_mount_bolt_radius, 0, -1])
                cylinder(d=3.4, h=height + 2);
}

module soil_chamber() {
    difference() {
        union() {
            difference() {
                union() {
                    cylinder(d=soil_chamber_outer_diameter, h=soil_chamber_height);
                    cylinder(d=soil_chamber_flange_diameter, h=soil_chamber_flange_height);
                }
                translate([0, 0, -1])
                    cylinder(d=soil_chamber_inner_diameter,
                             h=soil_chamber_height - soil_chamber_roof_thickness + 1);
            }
            for (x_pos = [-soil_chamber_sensor_post_offset_x, soil_chamber_sensor_post_offset_x])
                translate([x_pos, 0, sensor_tray_mount_height + sensor_tray_thickness])
                    soil_chamber_sensor_post();
        }
        flange_holes(soil_chamber_flange_height);
        translate([0, 0, soil_chamber_height - soil_chamber_roof_thickness - 1]) {
            cylinder(d=electronics_shell_cable_hole_diameter, h=soil_chamber_roof_thickness + 2);
            tube_bolt_holes(soil_chamber_roof_thickness + 2);
            translate([soil_chamber_vent_offset_x, 0, 0])
                cylinder(d=soil_chamber_vent_diameter, h=soil_chamber_roof_thickness + 2);
        }
        translate([0, 0, soil_chamber_height - electronics_shell_gasket_groove_depth])
            seal_ring(electronics_shell_gasket_center_diameter, electronics_shell_gasket_width, electronics_shell_gasket_groove_depth + 0.1);
    }
}

module ground_ring() {
    difference() {
        union() {
            translate([0, 0, -ground_ring_insert_depth])
                cylinder(d1=ground_ring_outer_diameter - 4, d2=ground_ring_outer_diameter,
                         h=ground_ring_insert_depth);
            cylinder(d=ground_ring_outer_diameter, h=ground_ring_spigot_height);
            translate([0, 0, -soil_chamber_flange_height])
                cylinder(d=soil_chamber_flange_diameter, h=soil_chamber_flange_height);
        }
        translate([0, 0, -ground_ring_insert_depth - 1])
            cylinder(d=ground_ring_inner_diameter,
                     h=ground_ring_insert_depth + ground_ring_spigot_height + 2);
        translate([0, 0, -soil_chamber_flange_height])
            flange_holes(soil_chamber_flange_height);
        translate([0, 0, -ground_ring_gasket_groove_depth])
            seal_ring(chamber_gasket_center_diameter, chamber_gasket_width, ground_ring_gasket_groove_depth + 0.1);
        for (angle = [45 : 90 : 315])
            rotate([0, 0, angle])
                translate([soil_chamber_mount_bolt_radius, 0, -soil_chamber_flange_height - 0.1])
                    cylinder(d=8.3, h=2.5, $fn=6);
    }
}

module sensor_tray() {
    difference() {
        translate([0, 0, sensor_tray_thickness / 2])
            rotate([-90, 0, 0])
                rounded_panel_xz(sensor_tray_width, sensor_tray_depth, sensor_tray_thickness, 3);
        for (x_pos = [-soil_chamber_sensor_post_offset_x, soil_chamber_sensor_post_offset_x])
            translate([x_pos, 0, -1])
                cylinder(d=3.4, h=sensor_tray_thickness + 2);
        for (sensor = [[-15, hardware_scd41_board_width, hardware_scd41_board_depth],
                       [15, hardware_bme280_board_width, hardware_bme280_board_depth]]) {
            translate([sensor[0], 0, sensor_tray_thickness / 2])
                cube([sensor[1] - 6, sensor[2] - 4,
                      sensor_tray_thickness + 2], center=true);
            for (side = [-1, 1])
                translate([sensor[0], side * (sensor[2] / 2 + 2),
                           sensor_tray_thickness / 2])
                    cube([sensor[1] + 2, 2, sensor_tray_thickness + 2], center=true);
        }
    }
}

module vent_plug() {
    cylinder(d=soil_chamber_vent_diameter + 8, h=3);
    translate([0, 0, 3])
        cylinder(d1=soil_chamber_vent_diameter + 0.4, d2=soil_chamber_vent_diameter - 0.8, h=5);
}

module hinge_pin() {
    translate([-35, -0.7, 0]) cube([70, 1.4, 1.4]);
    translate([-36, -2, 0]) cube([2, 4, 1.4]);
}

module cable_grommet(wall_height=cable_grommet_wall_height) {
    difference() {
        union() {
            cylinder(d=electronics_shell_cable_hole_diameter + 2, h=1);
            translate([0, 0, 1])
                cylinder(d=electronics_shell_cable_hole_diameter + 0.2, h=wall_height);
            translate([0, 0, wall_height + 1])
                cylinder(d=electronics_shell_cable_hole_diameter + 2, h=1);
        }
        translate([0, 0, -1])
            cylinder(d=cable_grommet_cable_diameter, h=wall_height + 4);
    }
}

module display_back_cut() {
    translate([0, -display_pod_mount_offset_y, 0])
        cylinder(d=electronics_shell_outer_diameter + rear_saddle_fit_clearance, h=electronics_shell_height, center=true);
}

module display_connections() {
    translate([0, 22, display_backplate_cable_offset_z]) slot_through_y(18, 10, 28);
    for (x_pos = [-display_backplate_mount_offset_x, display_backplate_mount_offset_x], z_pos = display_backplate_mount_offsets_z)
        translate([x_pos, 22, z_pos])
            rotate([90, 0, 0]) cylinder(d=3.4, h=28, center=true);
}

module display_gasket() {
    difference() {
        intersection() {
            translate([0, -display_pod_mount_offset_y, -display_backplate_adapter_height / 2 + display_backplate_cable_offset_z])
                seal_ring(electronics_shell_outer_diameter + display_gasket_thickness,
                          display_gasket_thickness, display_backplate_adapter_height);
            translate([0, 22, display_backplate_cable_offset_z])
                cube([display_backplate_adapter_width, 24, display_backplate_adapter_height], center=true);
        }
        display_connections();
    }
}

module electronics_shell() {
    difference() {
        union() {
            cylinder(d=electronics_shell_outer_diameter, h=electronics_shell_height);
            cylinder(d=electronics_shell_flange_diameter, h=electronics_shell_flange_height);
            for (side = [-1, 1])
                hull() {
                    translate([side * (electronics_shell_outer_diameter / 2 - electronics_shell_wall_thickness / 2), 0,
                               electronics_shell_height - 20])
                        cylinder(d=electronics_shell_wall_thickness, h=0.2);
                    translate([side * top_cap_mount_offset_x, 0, electronics_shell_height - 8])
                        cylinder(d=top_cap_mount_boss_diameter, h=8);
                }
        }
        translate([0, 0, electronics_shell_floor_thickness])
            cylinder(d=electronics_shell_inner_diameter, h=electronics_shell_height + 1);
        translate([0, 0, -1])
            cylinder(d=electronics_shell_cable_hole_diameter, h=electronics_shell_floor_thickness + 2);
        tube_bolt_holes(electronics_shell_flange_height);
        translate([0, -electronics_shell_outer_diameter / 2, display_pod_mount_height + display_backplate_cable_offset_z])
            slot_through_y(18, 10, 16);
        for (x_pos = [-display_backplate_mount_offset_x, display_backplate_mount_offset_x], z_pos = display_backplate_mount_offsets_z)
            translate([x_pos, -electronics_shell_outer_diameter / 2,
                       display_pod_mount_height + z_pos])
                rotate([90, 0, 0]) cylinder(d=3.4, h=16, center=true);
        for (side = [-1, 1])
            translate([side * top_cap_mount_offset_x, 0, electronics_shell_height - 10])
                cylinder(d=top_cap_mount_pilot_diameter, h=10.1);
    }
}

module board_tray() {
    translate([0, 0, electronics_shell_floor_thickness + board_tray_base_thickness / 2])
        cube([2 * board_tray_rail_offset_x + board_tray_rail_width,
              board_tray_rail_depth, board_tray_base_thickness], center=true);
    for (side = [-1, 1]) {
        translate([side * board_tray_rail_offset_x, 0,
                   electronics_shell_floor_thickness + board_tray_height / 2])
            cube([board_tray_rail_width, board_tray_rail_depth, board_tray_height], center=true);
        hull() {
            translate([side * (board_tray_rail_offset_x + board_tray_rail_width / 2 + board_tray_gusset_width / 2),
                       0, electronics_shell_floor_thickness + board_tray_base_thickness / 2])
                cube([board_tray_gusset_width + 0.6, board_tray_rail_depth,
                      board_tray_base_thickness], center=true);
            translate([side * (board_tray_rail_offset_x + board_tray_rail_width / 2 - 0.2),
                       0, electronics_shell_floor_thickness + board_tray_gusset_height])
                cube([0.4, board_tray_rail_depth, 0.2], center=true);
        }
    }
}

module rear_saddle() {
    outer_saddle_d = electronics_shell_outer_diameter + 2 * rear_saddle_thickness;
    inner_saddle_d = electronics_shell_outer_diameter + rear_saddle_fit_clearance;
    slot_y_center = electronics_shell_outer_diameter / 2 + rear_saddle_thickness / 2;
    difference() {
        union() {
        intersection() {
            difference() {
                cylinder(d=outer_saddle_d, h=rear_saddle_height, center=true);
                cylinder(d=inner_saddle_d, h=rear_saddle_height + 1, center=true);
            }
            translate([0, outer_saddle_d / 4, 0])
                cube([outer_saddle_d, outer_saddle_d, rear_saddle_height + 1], center=true);
        }
        for (z_pos = [-rear_saddle_ubolt_pair_spacing_z / 2, rear_saddle_ubolt_pair_spacing_z / 2])
            hull() {
                translate([0, outer_saddle_d / 2 - 9, z_pos])
                    rounded_panel_xz(rear_saddle_pad_width + 4, rear_saddle_pad_height + 4, 2, 4);
                translate([0, outer_saddle_d / 2 + rear_saddle_pad_extension - 1, z_pos])
                    rounded_panel_xz(rear_saddle_pad_width, rear_saddle_pad_height, 2, 3);
            }
        }
        cylinder(d=inner_saddle_d, h=rear_saddle_height + 1, center=true);
        for (z_pos = [-rear_saddle_ubolt_pair_spacing_z / 2, rear_saddle_ubolt_pair_spacing_z / 2]) {
            for (x_pos = [-rear_saddle_ubolt_center_spacing / 2, rear_saddle_ubolt_center_spacing / 2]) {
                translate([x_pos, slot_y_center, z_pos])
                    slot_through_y(rear_saddle_slot_length, rear_saddle_slot_width,
                                   rear_saddle_thickness + 8 + 2 * rear_saddle_pad_extension);
            }
        }
    }
}

module display_pod() {
    hole_x = hardware_display_pcb_width / 2 - hardware_display_hole_inset;
    hole_z = hardware_display_pcb_height / 2 - hardware_display_hole_inset;
    difference() {
        union() {
            difference() {
                rounded_panel_xz(display_pod_width, display_pod_height, display_pod_depth, 3);
                translate([0, -display_pod_depth / 2 - 0.5, 0])
                    cube([display_pod_window_width, 12, display_pod_window_height], center=true);
                translate([0, 2, 0])
                    cube([hardware_display_module_width + 1, display_pod_depth - 2,
                          hardware_display_module_height + 1], center=true);
            }
            for (x_pos = [-display_pod_frame_bolt_offset_x, display_pod_frame_bolt_offset_x],
                 z_pos = [-display_pod_frame_bolt_offset_z, display_pod_frame_bolt_offset_z])
                translate([x_pos, display_pod_depth / 2 - display_pod_frame_pilot_depth / 2, z_pos])
                    rotate([90, 0, 0])
                        cylinder(d=display_pod_frame_boss_diameter,
                                 h=display_pod_frame_pilot_depth, center=true);
            for (x_pos = [-hole_x, hole_x]) {
                for (z_pos = [-hole_z, hole_z]) {
                    translate([x_pos, 7, z_pos])
                        rotate([90, 0, 0])
                            cylinder(d=7, h=6, center=true);
                    translate([x_pos < 0 ? -42 : 42, 8, z_pos])
                        cube([14, 4, 7], center=true);
                }
            }
            for (x_pos = [-24.5, 24.5]) {
                translate([x_pos, -display_pod_depth / 2 - 1.2,
                           display_pod_height / 2])
                    rotate([0, 90, 0])
                        difference() {
                            cylinder(d=display_lid_hinge_barrel_diameter,
                                     h=display_pod_hinge_knuckle_length, center=true);
                            cylinder(d=display_lid_hinge_hole_diameter,
                                     h=display_pod_hinge_knuckle_length + 1, center=true);
                        }
                intersection() {
                    hull() {
                        translate([x_pos, -display_pod_depth / 2 - 1.2, display_pod_height / 2])
                            rotate([0, 90, 0])
                                cylinder(d=display_lid_hinge_barrel_diameter,
                                         h=display_pod_hinge_knuckle_length, center=true);
                        translate([x_pos, -display_pod_depth / 2 + 1.5, display_pod_height / 2 - 5])
                            rounded_panel_xz(display_pod_hinge_knuckle_length, 4, 3, 1);
                    }
                    translate([x_pos, -display_pod_depth / 2 + 5, display_pod_height / 2 - 2])
                        cube([display_pod_hinge_knuckle_length, 10, 14], center=true);
                }
            }
        }
        for (x_pos = [-24.5, 24.5])
            translate([x_pos, -display_pod_depth / 2 - 1.2, display_pod_height / 2])
                rotate([0, 90, 0])
                    cylinder(d=display_lid_hinge_hole_diameter,
                             h=display_pod_hinge_knuckle_length + 1, center=true);
        translate([0, -display_pod_depth / 2 - 1.2, display_pod_height / 2])
            rotate([0, 90, 0])
                cylinder(d=display_lid_hinge_barrel_diameter + 2 * print_fit_clearance,
                         h=display_lid_hinge_knuckle_length + 0.4, center=true);
        for (x_pos = [-display_pod_frame_bolt_offset_x, display_pod_frame_bolt_offset_x],
             z_pos = [-display_pod_frame_bolt_offset_z, display_pod_frame_bolt_offset_z])
            translate([x_pos, display_pod_depth / 2 - display_pod_frame_pilot_depth / 2 + 0.1, z_pos])
                rotate([90, 0, 0])
                    cylinder(d=display_pod_frame_pilot_diameter,
                             h=display_pod_frame_pilot_depth, center=true);
        for (x_pos = [-hole_x, hole_x]) {
            for (z_pos = [-hole_z, hole_z]) {
                translate([x_pos, 7, z_pos])
                    rotate([90, 0, 0])
                        cylinder(d=hardware_display_hole_diameter + 0.3, h=8, center=true);
            }
        }
    }
}

module display_backplate() {
    difference() {
        union() {
            translate([0, display_pod_depth / 2 + 1.5, 0])
                rounded_panel_xz(display_pod_width, display_pod_height, 3, 3);
            translate([0, 21.9, display_backplate_cable_offset_z])
                cube([display_backplate_adapter_width, 12.2, display_backplate_adapter_height], center=true);
            for (x_pos = [-display_pod_frame_bolt_offset_x, display_pod_frame_bolt_offset_x],
                 z_pos = [-display_pod_frame_bolt_offset_z, display_pod_frame_bolt_offset_z])
                translate([x_pos, display_pod_depth / 2 + 2.9, z_pos])
                    rotate([-90, 0, 0])
                        cylinder(d1=display_pod_frame_boss_diameter,
                                 d2=display_pod_frame_boss_diameter - 2,
                                 h=display_backplate_washer_pad_height + 0.1);
        }
        display_back_cut();
        display_connections();
        for (x_pos = [-display_pod_frame_bolt_offset_x, display_pod_frame_bolt_offset_x],
             z_pos = [-display_pod_frame_bolt_offset_z, display_pod_frame_bolt_offset_z])
            translate([x_pos, display_pod_depth / 2 + 1.5, z_pos])
                rotate([90, 0, 0])
                    cylinder(d=3.4, h=5 + 2 * display_backplate_washer_pad_height, center=true);
    }
}

module display_lid(open_angle=display_lid_open_angle) {
    assert(open_angle >= 0 && open_angle <= 110,
           "Displayklappe: Oeffnungswinkel muss zwischen 0 und 110 Grad liegen.");
    lid_hinge_y = -display_pod_depth / 2 - 1.2;
    lid_hinge_z = display_pod_height / 2;
    plate_y = -display_lid_hinge_barrel_diameter / 2 + display_lid_thickness / 2;
    translate([0, lid_hinge_y, lid_hinge_z])
        rotate([-open_angle, 0, 0])
            difference() {
                union() {
                translate([0, plate_y, -display_pod_height / 2])
                    rounded_panel_xz(display_pod_width + 2, display_pod_height + 2,
                                     display_lid_thickness, 2);
                rotate([0, 90, 0])
                    cylinder(d=display_lid_hinge_barrel_diameter,
                             h=display_lid_hinge_knuckle_length, center=true);
                intersection() {
                    hull() {
                        rotate([0, 90, 0])
                            cylinder(d=display_lid_hinge_barrel_diameter,
                                     h=display_lid_hinge_knuckle_length, center=true);
                        translate([0, plate_y, -5])
                            rounded_panel_xz(display_lid_hinge_knuckle_length, 4,
                                             display_lid_thickness, 1);
                    }
                    translate([0, plate_y, -3])
                        cube([display_lid_hinge_knuckle_length, display_lid_thickness, 12], center=true);
                }
                translate([0, plate_y, -display_pod_height - 1])
                    cube([18, display_lid_thickness, 6], center=true);
                }
                rotate([0, 90, 0])
                    cylinder(d=display_lid_hinge_hole_diameter,
                             h=display_lid_hinge_knuckle_length + 1, center=true);
                for (x_pos = [-24.5, 24.5])
                    translate([x_pos, 0, 0])
                        rotate([0, 90, 0])
                            cylinder(d=display_lid_hinge_barrel_diameter + 2 * print_fit_clearance,
                                     h=display_pod_hinge_knuckle_length + 0.4, center=true);
            }
}

module top_cap() {
    difference() {
        union() {
            cylinder(d=sensor_hood_outer_diameter, h=top_cap_thickness);
            for (side = [-1, 1])
                hull() {
                    translate([side * (electronics_shell_outer_diameter / 2 - 1), 0, 0])
                        cylinder(d=top_cap_mount_boss_diameter, h=top_cap_thickness);
                    translate([side * top_cap_mount_offset_x, 0, 0])
                        cylinder(d=top_cap_mount_boss_diameter, h=top_cap_thickness);
                }
            difference() {
                translate([0, 0, top_cap_thickness - 0.1])
                    cylinder(d=sensor_hood_inner_diameter - 2 * print_fit_clearance, h=6.1);
                translate([0, 0, top_cap_thickness])
                    cylinder(d=sensor_hood_inner_diameter - 2 * print_fit_clearance - 6, h=7);
            }
            for (side = [-1, 1])
                intersection() {
                    translate([0, side * (sensor_hood_inner_diameter / 2 - print_fit_clearance - 1.5),
                               top_cap_thickness + 3])
                        rotate([90, 0, 0])
                            cylinder(d=top_cap_hood_boss_diameter,
                                     h=top_cap_hood_boss_depth, center=true);
                    cylinder(d=sensor_hood_inner_diameter - 2 * print_fit_clearance,
                             h=top_cap_thickness + 6);
                }
        }
        translate([0, 0, -7]) cylinder(d=electronics_shell_cable_hole_diameter, h=11);
        translate([0, 0, -0.1])
            seal_ring(electronics_shell_gasket_center_diameter, electronics_shell_gasket_width, electronics_shell_gasket_groove_depth + 0.1);
        for (y_pos = [-7, 7])
            translate([16, y_pos, top_cap_thickness / 2])
                cube([15, 2, top_cap_thickness + 2], center=true);
        for (side = [-1, 1]) {
            translate([side * top_cap_mount_offset_x, 0, -1])
                cylinder(d=top_cap_mount_hole_diameter, h=top_cap_thickness + 2);
            translate([0, side * (sensor_hood_inner_diameter / 2 - print_fit_clearance - 1.5),
                       top_cap_thickness + 3])
                rotate([90, 0, 0]) cylinder(d=2.8, h=8, center=true);
        }
    }
}

module vented_sensor_hood() {
    difference() {
        union() {
            cylinder(d=sensor_hood_outer_diameter, h=sensor_hood_height - sensor_hood_roof_thickness);
            translate([0, 0, sensor_hood_height - sensor_hood_roof_thickness])
                cylinder(d=sensor_hood_outer_diameter + sensor_hood_roof_overhang,
                         h=sensor_hood_roof_thickness);
        }
        translate([0, 0, -1])
            cylinder(d=sensor_hood_inner_diameter, h=sensor_hood_height - sensor_hood_roof_thickness + 1);
        for (side = [-1, 1])
            translate([0, side * (sensor_hood_outer_diameter / 2 - sensor_hood_wall_thickness / 2), 3])
                rotate([90, 0, 0]) cylinder(d=3.4, h=8, center=true);
        translate([0, 0, sensor_hood_height - sensor_hood_roof_thickness / 2])
            cube([gps_radome_inner_width + gps_radome_entry_clearance,
                  gps_radome_inner_depth + gps_radome_entry_clearance,
                  sensor_hood_roof_thickness + 1], center=true);
            for (x_pos = [-19, 19])
                translate([x_pos, 0, sensor_hood_height - sensor_hood_roof_thickness - 1])
                cylinder(d=3.4, h=sensor_hood_roof_thickness + 2);
        for (row = [0 : sensor_hood_louver_rows - 1]) {
            for (angle = [0 : 360 / sensor_hood_louver_count : 359]) {
                rotate([0, 0, angle])
                    translate([0, -sensor_hood_outer_diameter / 2,
                               8 + row * 8])
                        cube([sensor_hood_louver_width,
                              sensor_hood_wall_thickness + 3,
                              sensor_hood_louver_height], center=true);
            }
        }
    }
}

module gps_radome() {
    difference() {
        union() {
            cylinder(d=gps_radome_flange_diameter, h=gps_radome_flange_height);
            translate([0, 0, gps_radome_flange_height + gps_radome_height / 2])
                rotate([-90, 0, 0])
                    rounded_panel_xz(gps_radome_outer_width, gps_radome_outer_depth,
                                     gps_radome_height, 3);
        }
        translate([0, 0, (gps_radome_flange_height + gps_radome_inner_height) / 2])
            cube([gps_radome_inner_width, gps_radome_inner_depth,
                  gps_radome_flange_height + gps_radome_inner_height + 0.2], center=true);
        for (x_pos = [-19, 19])
            translate([x_pos, 0, -1]) cylinder(d=3.4, h=gps_radome_flange_height + 2);
    }
}

module soil_probe_guide() {
    difference() {
        rotate([-90, 0, 0])
            rounded_panel_xz(soil_probe_guide_inner_width + 8, soil_probe_guide_inner_depth + 8,
                             soil_probe_guide_height, 2);
        cube([soil_probe_guide_inner_width, soil_probe_guide_inner_depth,
              soil_probe_guide_height + 1], center=true);
    }
}

module hardware_keepouts() {
    color([0.1, 0.55, 0.85, 0.55])
        translate([0, 0, electronics_shell_floor_thickness + hardware_main_board_height / 2 + 3])
            cube([hardware_main_board_width, hardware_main_board_depth, hardware_main_board_height], center=true);
    color([0.95, 0.65, 0.1, 0.65])
        translate([electronics_shell_inner_diameter / 2 - hardware_lte_antenna_thickness / 2 - 1,
                   0, electronics_shell_floor_thickness + hardware_lte_antenna_length / 2 + 8])
            cube([hardware_lte_antenna_thickness, hardware_lte_antenna_width,
                  hardware_lte_antenna_length], center=true);
    color([0.2, 0.8, 0.3, 0.7])
        translate([16, 0, electronics_shell_height + top_cap_thickness + hardware_bme280_board_height / 2])
            cube([hardware_bme280_board_width, hardware_bme280_board_depth, hardware_bme280_board_height], center=true);
    color([0.1, 0.8, 0.7, 0.7])
        translate([-15, 0, sensor_tray_mount_height + sensor_tray_thickness + hardware_scd41_board_height / 2 - electronics_shell_mount_height])
            cube([hardware_scd41_board_width, hardware_scd41_board_depth, hardware_scd41_board_height], center=true);
    color([0.2, 0.8, 0.3, 0.7])
        translate([15, 0, sensor_tray_mount_height + sensor_tray_thickness + hardware_bme280_board_height / 2 - electronics_shell_mount_height])
            cube([hardware_bme280_board_width, hardware_bme280_board_depth, hardware_bme280_board_height], center=true);
    color([0.95, 0.85, 0.15, 0.8])
        translate([0, 25, -hardware_soil_probe_length / 2 - electronics_shell_mount_height])
            cube([hardware_soil_probe_width, hardware_soil_probe_thickness,
                  hardware_soil_probe_length], center=true);
    color([0.75, 0.75, 0.75, 0.9])
        translate([30, 25, -hardware_ds18b20_probe_length / 2 - electronics_shell_mount_height])
            cylinder(d=hardware_ds18b20_probe_diameter,
                     h=hardware_ds18b20_probe_length, center=true);
    color([0.8, 0.2, 0.7, 0.7])
        translate([-10, -8, electronics_shell_height - 20])
            cube([hardware_lis3dh_board_width, hardware_lis3dh_board_depth,
                  hardware_lis3dh_board_height], center=true);
    color([0.95, 0.85, 0.2, 0.75])
        translate([0, 0, electronics_shell_height + top_cap_thickness + sensor_hood_height + gps_radome_flange_height +
                   gps_radome_inner_height / 2])
            cube([hardware_gps_patch_width, hardware_gps_patch_depth, hardware_gps_patch_height], center=true);
}

module assembly() {
    if (show_soil_chamber)
        color([0.65, 0.72, 0.69, 0.55]) soil_chamber();
    if (show_ground_ring)
        color([0.35, 0.39, 0.32]) ground_ring();
    if (show_sensor_tray)
        color([0.7, 0.72, 0.65]) translate([0, 0, sensor_tray_mount_height]) sensor_tray();
    if (show_soil_chamber && !soil_chamber_vent_open)
        color([0.8, 0.5, 0.2])
            translate([soil_chamber_vent_offset_x, 0, soil_chamber_height + 3]) rotate([180, 0, 0]) vent_plug();
    if (show_gaskets) {
        if (show_ground_ring && show_soil_chamber)
            color([0.85, 0.3, 0.2]) translate([0, 0, -ground_ring_gasket_groove_depth])
                seal_ring(chamber_gasket_center_diameter, chamber_gasket_width, chamber_gasket_height);
        if (show_soil_chamber && show_electronics_shell)
            color([0.85, 0.3, 0.2])
                translate([0, 0, soil_chamber_height - electronics_shell_gasket_groove_depth])
                    seal_ring(electronics_shell_gasket_center_diameter, electronics_shell_gasket_width, electronics_shell_gasket_height);
        if (show_soil_chamber && show_electronics_shell)
            color([0.85, 0.3, 0.2])
                translate([0, 0, soil_chamber_height - soil_chamber_roof_thickness - 1]) cable_grommet();
        if (show_top_cap && show_electronics_shell)
            color([0.85, 0.3, 0.2])
                translate([0, 0, electronics_shell_mount_height + electronics_shell_height])
                    seal_ring(electronics_shell_gasket_center_diameter, electronics_shell_gasket_width, electronics_shell_gasket_height);
        if (show_top_cap && show_electronics_shell)
            color([0.85, 0.3, 0.2])
                translate([0, 0, electronics_shell_mount_height + electronics_shell_height - 1]) cable_grommet(top_cap_thickness);
        if (show_display_backplate && show_electronics_shell)
            color([0.85, 0.3, 0.2])
                translate([0, display_pod_mount_offset_y, electronics_shell_mount_height + display_pod_mount_height])
                    display_gasket();
    }
    translate([0, 0, electronics_shell_mount_height]) {
    if (show_electronics_shell)
        color([0.23, 0.27, 0.25]) electronics_shell();
    if (show_board_tray)
        color([0.33, 0.37, 0.34]) board_tray();
    if (show_rear_saddle)
        color([0.28, 0.31, 0.29])
            translate([0, 0, rear_saddle_height / 2 + 22]) rear_saddle();
    if (show_sensor_hood)
        color([0.34, 0.38, 0.35])
            translate([0, 0, electronics_shell_height + top_cap_thickness]) vented_sensor_hood();
    if (show_top_cap)
        color([0.34, 0.38, 0.35])
            translate([0, 0, electronics_shell_height]) top_cap();
    if (show_gps_radome)
        color([0.28, 0.31, 0.29])
            translate([0, 0, electronics_shell_height + top_cap_thickness + sensor_hood_height]) gps_radome();
    if (show_display_pod)
        color([0.22, 0.25, 0.23])
            translate([0, display_pod_mount_offset_y, display_pod_mount_height]) display_pod();
    if (show_display_backplate)
        color([0.3, 0.33, 0.3])
            translate([0, display_pod_mount_offset_y, display_pod_mount_height]) display_backplate();
    if (show_display_lid)
        color([0.35, 0.39, 0.36])
            translate([0, display_pod_mount_offset_y, display_pod_mount_height]) display_lid();
    if (show_hardware_keepouts && $preview) hardware_keepouts();
    }
}

// Export one physical component at a time; assembly is for placement preview.
module clearance_check_geometry() {
    translate([200, 200, 200]) cube([1, 1, 1]);
    if (clearance_check == "hinge")
        intersection() {
            union() {
                display_pod();
                display_backplate();
            }
            display_lid(clearance_check_angle);
        }
    else if (clearance_check == "board_tube")
        intersection() {
            board_tray();
            electronics_shell();
            translate([-100, -100, electronics_shell_floor_thickness + 0.05])
                cube([200, 200, electronics_shell_height]);
        }
    else if (clearance_check == "board_envelope")
        intersection() {
            board_tray();
            translate([0, 0, electronics_shell_floor_thickness + hardware_main_board_height / 2 + 3])
                    cube([hardware_main_board_width, hardware_main_board_depth,
                        hardware_main_board_height - 0.1], center=true);
        }
    else if (clearance_check == "display_envelope")
        intersection() {
            display_pod();
            translate([0, 4 - hardware_display_depth / 2, 0])
                    cube([hardware_display_module_width, hardware_display_depth - 0.1,
                        hardware_display_module_height], center=true);
        }
    else if (clearance_check == "cap_hood")
        intersection() {
            top_cap();
            translate([0, 0, top_cap_thickness]) vented_sensor_hood();
            translate([-100, -100, top_cap_thickness + 0.05]) cube([200, 200, sensor_hood_height]);
        }
    else if (clearance_check == "cap_sensor")
        intersection() {
            top_cap();
            translate([16, 0, top_cap_thickness + hardware_bme280_board_height / 2])
                cube([hardware_bme280_board_width, hardware_bme280_board_depth,
                        hardware_bme280_board_height - 0.1], center=true);
        }
    else if (clearance_check == "saddle_tube")
        intersection() {
            rear_saddle();
            cylinder(d=electronics_shell_outer_diameter, h=rear_saddle_height + 2, center=true);
        }
    else
        assert(false, str("Unknown clearance check: ", clearance_check));
}

if (clearance_check != "") {
    clearance_check_geometry();
} else if (part_to_render == "assembly") {
    assembly();
} else if (part_to_render == "soil_chamber") {
    translate([0, 0, print_orientation ? soil_chamber_height : 0])
        rotate([print_orientation ? 180 : 0, 0, 0]) soil_chamber();
} else if (part_to_render == "sensor_post_test") {
    sensor_post_test();
} else if (part_to_render == "ground_ring") {
    translate([0, 0, print_orientation ? ground_ring_spigot_height : 0])
        rotate([print_orientation ? 180 : 0, 0, 0]) ground_ring();
} else if (part_to_render == "sensor_tray") {
    sensor_tray();
} else if (part_to_render == "vent_plug") {
    vent_plug();
} else if (part_to_render == "cable_grommet") {
    cable_grommet();
} else if (part_to_render == "top_grommet") {
    cable_grommet(top_cap_thickness);
} else if (part_to_render == "chamber_gasket") {
    seal_ring(chamber_gasket_center_diameter, chamber_gasket_width, chamber_gasket_height);
} else if (part_to_render == "body_gasket" || part_to_render == "top_gasket") {
    seal_ring(electronics_shell_gasket_center_diameter, electronics_shell_gasket_width, electronics_shell_gasket_height);
} else if (part_to_render == "display_gasket") {
    translate([0, 0, print_orientation ? display_backplate_adapter_height / 2 - display_backplate_cable_offset_z : 0])
        display_gasket();
} else if (part_to_render == "hinge_pin") {
    hinge_pin();
} else if (part_to_render == "electronics_shell") {
    electronics_shell();
} else if (part_to_render == "board_tray") {
    translate([0, 0, print_orientation ? -electronics_shell_floor_thickness : 0]) board_tray();
} else if (part_to_render == "rear_saddle") {
    translate([0, 0, print_orientation ? rear_saddle_height / 2 : 0]) rear_saddle();
} else if (part_to_render == "display_pod") {
    translate([0, 0, print_orientation ? display_pod_depth / 2 : 0])
        rotate([print_orientation ? -90 : 0, 0, 0]) display_pod();
} else if (part_to_render == "display_backplate") {
    translate([0, 0, print_orientation ? -display_pod_depth / 2 : 0])
        rotate([print_orientation ? 90 : 0, 0, 0]) display_backplate();
} else if (part_to_render == "display_lid") {
    translate([0, 0, print_orientation ? display_pod_depth / 2 + 1.2 + display_lid_hinge_barrel_diameter / 2 : 0])
        rotate([print_orientation ? 90 : 0, 0, 0])
            display_lid(print_orientation ? 0 : display_lid_open_angle);
} else if (part_to_render == "top_cap") {
    top_cap();
} else if (part_to_render == "sensor_hood") {
    translate([0, 0, print_orientation ? sensor_hood_height : 0])
        rotate([print_orientation ? 180 : 0, 0, 0]) vented_sensor_hood();
} else if (part_to_render == "gps_radome") {
    translate([0, 0, print_orientation ? gps_radome_flange_height + gps_radome_height : 0])
        rotate([print_orientation ? 180 : 0, 0, 0]) gps_radome();
} else if (part_to_render == "soil_probe_guide") {
    translate([0, 0, print_orientation ? soil_probe_guide_height / 2 : 0]) soil_probe_guide();
} else {
    assert(false, str("Unknown part_to_render: ", part_to_render));
}