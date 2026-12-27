# How the sources of GISLibrary are shared out between the package targets (file names without
# ".cpp").
#
# GISLibrary still holds the dataset model, the readers, the portrayal run and the Windows display
# code in one directory; the Visual Studio project builds all of it.
#   opens100::dataset    every source except the ones listed in this file
#   opens100::portrayal  OPENS100_GISLIBRARY_PORTRAYAL_SOURCES
#   opens100::view       OPENS100_GISLIBRARY_VIEW_SOURCES
#   opens100::view-skia  OPENS100_GISLIBRARY_VIEW_SKIA_SOURCES
#
# Each target is closed: dataset alone, and portrayal on top of dataset and luascripting, link
# with --whole-archive and no undefined symbol.

# opens100::portrayal - what is to be drawn: the drawing instruction model (SENC_*), the manager
# that builds it from the output of the rules, the Lua host that answers the rules from an S-101
# dataset, the run itself (Lua 5.1 for S-101, XSLT 1.0 for the other products), and the
# instructions as JSON text (DisplayListJson). DisplayListPainter is the S-100 side of drawing
# them on an IRenderer, DrawingOrder says which of them a view shows and in what order and
# ColorPalette gives the colours of their tokens; SymbolPicture is a symbol of the catalogue as
# shapes and draws it on an IRenderer; PatternTile is the tile of a pattern fill and
# LineStylePicture a line style laid along a line. They are here until they get a target of
# their own. AlertCatalogue, AlertDetection and AreaClip find what an area on the chart touches
# of the geometry the rules flagged with an alert, and AlertDisplayList takes that geometry out
# of a display list.
set(OPENS100_GISLIBRARY_PORTRAYAL_SOURCES
    AlertCatalogue AlertDetection AlertDisplayList AreaClip
    ColorPalette DepthMaskStages DisplayListJson DisplayListPainter DrawingOrder LineStylePicture PCOutputSchemaManager PatternTile ProcessS101 S100LayerBuildPortrayal S100SpatialObjectPortrayal ViewingDate Chart1
    S101LuaScriptingReference host_data host_functions
    SENC_AreaInstruction SENC_AugmentedPath SENC_AugmentedRay SENC_Color SENC_ColorFill
    SENC_ColorProfile SENC_CompositeLineStyle SENC_DisplayList SENC_Element SENC_Font SENC_Hatch
    SENC_HatchFill SENC_Instruction SENC_LineInstruction SENC_LineStyle SENC_LineStyleBase
    SENC_LineStyleReference SENC_NullInstruction SENC_OverrideColor SENC_Pen SENC_Pixmap
    SENC_PointInstruction SENC_SimpleLineStyle SENC_Symbol SENC_SymbolFill SENC_Template
    SENC_TextInstruction SENC_TextPoint SENC_pixmapFill SymbolPicture)

# opens100::view - a view of layers: the layer manager, what opens a layer, the layers that draw
# themselves (grids, shapefiles, an exchange catalogue) and the overlays of a view. They draw on
# a ViewFrame and name no backend (Documents/TechDocs/2026-11-24-r8-view-on-every-platform.md).
set(OPENS100_GISLIBRARY_DISPLAY_SOURCES
    ChartFurniture ChartLegend ChartMeasure CoverageDataset DatasetSummary ExchangeCatalogue FeaturePick GISLibrary GeometryPainter Inventory InventoryItem
    LayerManager LayerOpen PortrayalRenderCache RouteCheck RouteCheckLayer RouteLayer S100EditRender ShipLayer S100ExchangeCatalogue FeatureHighlight
    S100LayerPortrayal S100Utilities SHPFile)

# opens100::view-skia - the frame of a view on the Skia backend.
set(OPENS100_GISLIBRARY_VIEW_SKIA_SOURCES
    SkiaViewFrame)

# Refers to the view code above: layers copied for editing, a product's portrayal catalogue,
# the set of layers shown from the System Database.
set(OPENS100_GISLIBRARY_DISPLAY_CLIENT_SOURCES
    DatasetLayerSet Product S101Factory)

# Needs the System Database module (opens100::sdb).
set(OPENS100_GISLIBRARY_SDB_SOURCES
    CatalogManager S128Catalogue SdbReaders SystemDatabaseChart SystemDatabaseSession)

# Base64 through OpenSSL; nothing in the dataset set calls it.
set(OPENS100_GISLIBRARY_OTHER_SOURCES
    Base64String)

set(OPENS100_GISLIBRARY_VIEW_SOURCES
    ${OPENS100_GISLIBRARY_DISPLAY_SOURCES}
    ${OPENS100_GISLIBRARY_DISPLAY_CLIENT_SOURCES}
    ${OPENS100_GISLIBRARY_SDB_SOURCES}
    ${OPENS100_GISLIBRARY_OTHER_SOURCES})

set(OPENS100_GISLIBRARY_NON_DATASET_SOURCES
    ${OPENS100_GISLIBRARY_PORTRAYAL_SOURCES}
    ${OPENS100_GISLIBRARY_VIEW_SKIA_SOURCES}
    ${OPENS100_GISLIBRARY_DISPLAY_SOURCES}
    ${OPENS100_GISLIBRARY_DISPLAY_CLIENT_SOURCES}
    ${OPENS100_GISLIBRARY_SDB_SOURCES}
    ${OPENS100_GISLIBRARY_OTHER_SOURCES})
