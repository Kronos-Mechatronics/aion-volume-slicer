#pragma once
#include "stdafx.h"
#include "CamBase.h"

// include math defines for M_PI
#include <corecrt_math_defines.h>
// hint from: https://discourse.mcneel.com/t/multithreading-in-rhino-c-plug-in/76122/5
#include <boost/thread/win32/mfc_thread_init.hpp>
//libslic3r includes
#include <Model.hpp>
#include <Print.hpp>
#include <libslic3r/GCode/ExtrusionOrder.hpp>
#include <optional>

class CamSlicer : public Aion::CamBase
{
public:
    // initialize with default name
    CamSlicer(const ON_UUID& plugin_uuid);
    ~CamSlicer() = default;
    // override class information
    // name of this cam block type
    virtual std::string getTypeName() const override { return "Volume"; };
    // short description of this cam block type
    virtual std::string getTypeShortDescription() const override { return "Slice a volumetric object"; }
    // Optional url to documentation for this cam block type.
    virtual std::string getDocumentationUrl() const override { return "https://documentation.kronos-mct.com/aion/latest/cam/volume/"; }
    // factory method to create a new instance of this cam block type
    virtual Aion::CamBase* createNewInstance() const override;

    // generate Toolpath of the contour CAM block
    bool generateToolpath(Aion::Errorlist& errors) override;
    // Get the icon for the CAM block
    virtual HICON getIcon(int size_x, int size_y) const override;
    // Expose options of this cam block to UI
    Aion::OptionsGroups getOptionsByGroup() override;
    // callback for when an option was changed in the UI.
    void onOptionChanged(const Aion::ConfigOptionBase* option, bool reset = false) override;
    // Respond to modified geometry in the document
    void onObjectChanged(const ON_UUID& uuid, ON::object_type type, bool deleted) override;

private:
    // Apply the options of this cam block to the slicer config
    // @param s_config: reference to the slicer config to apply the options to
    void applyConfigOptionsToSlicerConfig(Slic3r::DynamicPrintConfig& s_config);
    // Apply the fan settings of the tool's material to the slicer config.
    // @param s_config: reference to the slicer config to apply the fan settings to
    // @return true if the material has fan settings, false if there is no material or not a filament material
    bool applyMaterialFanSettings(Slic3r::DynamicPrintConfig& s_config) const;
    // build the slicer config: PrusaSlicer defaults < baseline .ini < cam block options < user config options
    // @param s_config: reference to the slicer config to build
    // @param errors: reference to error list to append errors/warnings/info messages
    // @return true if the slicer config was built successfully, false otherwise
    bool loadSlicerConfig(Slic3r::DynamicPrintConfig& s_config, Aion::Errorlist& errors);
    // Get the speed of an extrusion role from the print speed and the speed factors of this cam block.
    // The slicer only computes speeds during its gcode export, which is not used, so the speeds are not taken from the slicer config.
    // @param s_role: Slic3r ExtrusionRole to get the speed for
    // @param is_small_perimeter: whether the path belongs to a perimeter not longer than SMALL_PERIMETER_LENGTH
    // @param is_first_layer: whether the path is on the first layer, the first layer speed overrides all other speeds
    // @return the speed for the given extrusion role in mm/s
    double getSpeedForExtrusionRole(Slic3r::ExtrusionRole s_role, bool is_small_perimeter, bool is_first_layer) const;
    // Get the part cooling fan speed of a layer from the fan settings of the slicer config.
    // @param layer_index: index of the layer in this cam block, 0 is the first layer
    // @param layer_time: print time of the layer in s, after the slowdown to the minimum layer time
    // @return the fan speed in % (0-100)
    int getFanSpeedForLayer(size_t layer_index, double layer_time) const;
    // Compute the print time of the toolpaths of one layer from layer_begin to the end of the toolpaths.
    // @param layer_begin: index of the first toolpath 
    // @param fixed_time[out]: time of the travels in s, they are not slowed down
    // @param adjustable_time[out]: time of the ToolpathPaths in s, they can be slowed down
    void computeLayerTime(size_t layer_begin, double& fixed_time, double& adjustable_time) const;

    // Append the points of one element of a Slic3r SmoothPath to a ToolpathPath
    // @param path_ptr: pointer to the ToolpathPath to fill
    // @param s_element: the SmoothPath element to convert
    // @param path_z: Z height of the path
    // @param transform: transformation to apply to the points
    // @param dir: direction vector to apply to the points
    // @param is_small_perimeter: whether the path belongs to a perimeter not longer than SMALL_PERIMETER_LENGTH
    // @param is_first_layer: whether the path is on the first layer
    void createToolpathForSlicerpath(Aion::ToolpathPath* const path_ptr, const Slic3r::GCode::SmoothPathElement& s_element, double path_z, const ON_Xform& transform, const ON_3dVector& dir, bool is_small_perimeter, bool is_first_layer) const;

    // Convert a Slic3r SmoothPath into one ToolpathPath with start wiping.
    // The end wiping of the previous path is generated here, because it depends on the travel to this path (no retraction for short travels).
    // @param s_path: the SmoothPath to convert
    // @param path_z: Z height of the path
    // @param is_small_perimeter: whether the path belongs to a perimeter not longer than SMALL_PERIMETER_LENGTH
    // @param is_first_layer: whether the path is on the first layer
    // @param tool_config: pointer to the tool config to use for the extrusion
    // @param transform: transformation to apply to the points
    // @param dir: direction vector to apply to the points
    // @param layer_change[in,out]: true if this is the first path of a layer, set to false when the path was added
    // @param last_pos[out]: updated to the last point of the path in print coordinates
    void processSmoothPath(const Slic3r::GCode::SmoothPath& s_path, double path_z, bool is_small_perimeter, bool is_first_layer, const Aion::ToolConfig* tool_config, const ON_Xform& transform, const ON_3dVector& dir, bool& layer_change, std::optional<Slic3r::Point>& last_pos);

    // Convert the sorted extrusions of one layer (from Slic3r::GCode::ExtrusionOrder::get_extrusions) into ToolpathPaths
    // Order: skirt, brim, support, then the islands of the object layer and ironing.
    // @param s_extrusions: the sorted extrusions of the layer
    // @param s_layer_to_print: the object and support layer the extrusions belong to
    // @param layer_index: index of the layer in this cam block
    // @param tool_config: pointer to the tool config to use for the extrusion
    // @param transform: transformation to apply to the points
    // @param dir: direction vector to apply to the points
    // @param last_pos[out]: updated to the last point of the layer in print coordinates
    void processSortedExtrusions(const std::vector<Slic3r::GCode::ExtrusionOrder::ExtruderExtrusions>& s_extrusions, const Slic3r::GCode::ObjectLayerToPrint& s_layer_to_print, size_t layer_index, const Aion::ToolConfig* tool_config, const ON_Xform& transform, const ON_3dVector& dir, std::optional<Slic3r::Point>& last_pos);

private:
    // Components of the volume structure object in the Rhino scene
    Aion::ConfigOptionComponentVector* m_volume_components;
    // Slicing direction (build direction) of the volumes
    Aion::ConfigOptionDirection* m_orientation_vector;
    // Config option for the tool
    Aion::ConfigOptionTool* m_tool;
    // Config option to save the last used tool (not in the UI)
    Aion::ConfigOptionTool* m_last_tool;

    // Extrusion parameters
    Aion::ConfigOptionFloat* m_width;
    Aion::ConfigOptionFloat* m_height;
    Aion::ConfigOptionFloat* m_first_layer_height;
    // Base print speed
    Aion::ConfigOptionFloat* m_speed;
    // Container for the speeds per extrusion type in % of m_speed
    Aion::ConfigOptionContainer* m_speed_factors;
    Aion::ConfigOptionPercent* m_perimeter_speed;
    Aion::ConfigOptionPercent* m_small_perimeter_speed;
    Aion::ConfigOptionPercent* m_external_perimeter_speed;
    Aion::ConfigOptionPercent* m_infill_speed;
    Aion::ConfigOptionPercent* m_solid_infill_speed;
    Aion::ConfigOptionPercent* m_top_solid_infill_speed;
    Aion::ConfigOptionPercent* m_support_speed;
    Aion::ConfigOptionPercent* m_support_interface_speed;
    Aion::ConfigOptionPercent* m_bridge_speed;
    Aion::ConfigOptionPercent* m_over_bridge_speed;
    Aion::ConfigOptionPercent* m_gap_fill_speed;
    Aion::ConfigOptionPercent* m_first_layer_speed;

    // Filling options
    Aion::ConfigOptionInt* m_perimeters;
    Aion::ConfigOptionEnum* m_perimeter_generator;
    Aion::ConfigOptionInt* m_top_layers;
    Aion::ConfigOptionInt* m_bottom_layers;
    Aion::ConfigOptionPercent* m_infill_density;
    Aion::ConfigOptionEnum* m_infill_pattern;

    // Other
    Aion::ConfigOptionEnum* m_support;
    Aion::ConfigOptionFloat* m_brim_width;
    // Lift of the travel moves between the slicer paths, -1 to let Aion insert its global travel moves
    Aion::ConfigOptionFloat* m_travel_z_hop;
    // Additional PrusaSlicer options in .ini format, applied last
    Aion::ConfigOptionString* m_slicer_options;
    // Typed copy of the slicer config of the last generateToolpath call.
    // FullPrintConfig instead of PrintConfig, because region options like ironing_speed are not part of PrintConfig.
    Slic3r::FullPrintConfig m_print_config;
    // True if the fan speed is controllable
    bool m_has_fan_settings = false;
    // small epsilon to compare if points are equal.
    double slicerEPS = 0.0001;
};