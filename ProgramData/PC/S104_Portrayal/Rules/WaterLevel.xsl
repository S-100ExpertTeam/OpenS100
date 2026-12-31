<?xml version="1.0" encoding="UTF-8"?>
<xsl:transform xmlns:xsl="http://www.w3.org/1999/XSL/Transform" version="1.0">
  <xsl:output method="xml" encoding="UTF-8" indent="yes"/>
  <!-- A grid of water levels: the height in metres at each grid point, to one decimal, as "0.3".
       Where the points are too close to be read, the highest of each neighbourhood is written. -->
  <xsl:template match="WaterLevel[@primitive='Coverage']" priority="1">
    <coverageInstruction>
      <featureReference>
        <xsl:value-of select="@id"/>
      </featureReference>
      <viewingGroup>28</viewingGroup>
      <displayPlane>OVERRADAR</displayPlane>
      <drawingPriority>12</drawingPriority>
      <coverageFill>
        <attributeCode>waterLevelHeight</attributeCode>
        <placement>directPosition</placement>
        <!-- Heights a water level can have: a fill value the file does not name is not written. -->
        <lookup>
          <label>Water level</label>
          <range lower="-99" upper="99" closure="closedInterval"/>
          <digits decimals="1" champion="Largest" bodySize="10" decimalPoint="true">
            <color>CHBLK</color>
          </digits>
        </lookup>
      </coverageFill>
    </coverageInstruction>
  </xsl:template>
  <xsl:template match="WaterLevel[@primitive='Point']" priority="1">
    <xsl:if test="waterLevelHeight!= ''">
      <textInstruction>
        <featureReference>
          <xsl:value-of select="@id"/>
        </featureReference>
        <viewingGroup>28</viewingGroup>
        <displayPlane>OVERRADAR</displayPlane>
        <drawingPriority>12</drawingPriority>
        <textPoint verticalAlignment="Center">
          <element>
            <text>
              <xsl:apply-templates select="waterLevelHeight" mode="text"/>
            </text>
            <xsl:call-template name="textStyle">
              <xsl:with-param name="style">default</xsl:with-param>
            </xsl:call-template>
          </element>
          <offset>
            <x>3.51</x>
            <y>0</y>
          </offset>
        </textPoint>
      </textInstruction>
    </xsl:if>
  </xsl:template>
</xsl:transform>
