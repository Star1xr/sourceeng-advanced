#include "gamepadui_interface.h"
#include "gamepadui_genericconfirmation.h"
#include "gamepadui_util.h"
#include "filesystem.h"

#include "ienginevgui.h"
#include "vgui/ILocalize.h"
#include "vgui/ISurface.h"
#include "vgui/IVGui.h"

#include "tier0/memdbgon.h"

GamepadUIGenericConfirmationPanel::GamepadUIGenericConfirmationPanel( vgui::Panel *pParent, const char* pPanelName, const char* pTitle, const char* pText, std::function<void()> pCommand, bool bSmallFont, bool bShowCancel )
    : BaseClass( pParent, pPanelName )
    , m_pCommand( std::move( pCommand ) )
    , m_pszGenericConfirmationFontName( bSmallFont ? "Generic.Text.Font" : "GenericConfirmation.Font" )
{
    vgui::HScheme hScheme = vgui::scheme()->LoadSchemeFromFile( GAMEPADUI_DEFAULT_PANEL_SCHEME, "SchemePanel" );
    SetScheme( hScheme );

    GetFrameTitle() = GamepadUIString( pTitle );
    m_strText = GamepadUIString( pText );
    FooterButtonMask buttons = FooterButtons::Okay;
    if ( bShowCancel )
        buttons |= FooterButtons::Cancel;
    SetFooterButtons( buttons );

    Activate();

    UpdateGradients();
}

GamepadUIGenericConfirmationPanel::GamepadUIGenericConfirmationPanel( vgui::Panel *pParent, const char* pPanelName, const wchar_t* pTitle, const wchar_t* pText, std::function<void()> pCommand, bool bSmallFont, bool bShowCancel )
    : BaseClass( pParent, pPanelName )
    , m_pCommand( std::move( pCommand ) )
    , m_pszGenericConfirmationFontName( bSmallFont ? "Generic.Text.Font" : "GenericConfirmation.Font" )
{
    vgui::HScheme hScheme = vgui::scheme()->LoadSchemeFromFile( GAMEPADUI_DEFAULT_PANEL_SCHEME, "SchemePanel" );
    SetScheme( hScheme );

    GetFrameTitle() = GamepadUIString( pTitle );
    m_strText = GamepadUIString( pText );
    FooterButtonMask buttons = FooterButtons::Okay;
    if ( bShowCancel )
        buttons |= FooterButtons::Cancel;
    SetFooterButtons( buttons );

    Activate();

    UpdateGradients();
}

void GamepadUIGenericConfirmationPanel::SetExtraAction( const char *pOkLabel, const char *pExtraLabel, std::function<void()> pExtra )
{
    m_pExtra = std::move( pExtra );
    SetFooterButtons( FooterButtons::Okay | FooterButtons::Apply | FooterButtons::Cancel );
    for ( int i = 0; i < FooterButtons::MaxFooterButtons; i++ )
    {
        if ( !m_pFooterButtons[i] )
            continue;
        const FooterButton button = FooterButtons::GetButtonByIdx( i );
        if ( button == FooterButtons::Okay )
            m_pFooterButtons[i]->GetButtonText() = GamepadUIString( pOkLabel );
        else if ( button == FooterButtons::Apply )
            m_pFooterButtons[i]->GetButtonText() = GamepadUIString( pExtraLabel );
    }
}

void GamepadUIGenericConfirmationPanel::ApplySchemeSettings( vgui::IScheme* pScheme )
{
    BaseClass::ApplySchemeSettings( pScheme );

    m_hGenericConfirmationFont = pScheme->GetFont( m_pszGenericConfirmationFontName, true );
}

void GamepadUIGenericConfirmationPanel::PaintText()
{
    if ( m_strText.IsEmpty() )
        return;

    vgui::surface()->DrawSetTextColor( m_colGenericConfirmationColor );
    vgui::surface()->DrawSetTextFont( m_hGenericConfirmationFont );
    vgui::surface()->DrawSetTextPos( m_flGenericConfirmationOffsetX, m_flGenericConfirmationOffsetY );
    DrawPrintWrappedText( m_hGenericConfirmationFont, m_flGenericConfirmationOffsetX, m_flGenericConfirmationOffsetY, m_strText.String(), m_strText.Length(), GetWide() - 2 * m_flGenericConfirmationOffsetX, true );
}

void GamepadUIGenericConfirmationPanel::UpdateGradients()
{
    const float flTime = GamepadUI::GetInstance().GetTime();
    GamepadUI::GetInstance().GetGradientHelper()->ResetTargets( flTime );
    GamepadUI::GetInstance().GetGradientHelper()->SetTargetGradient( GradientSide::Up, { 1.0f, 1.0f }, flTime );
    GamepadUI::GetInstance().GetGradientHelper()->SetTargetGradient( GradientSide::Left, { 1.0f, 0.6667f }, flTime );
    GamepadUI::GetInstance().GetGradientHelper()->SetTargetGradient( GradientSide::Down, { 1.0f, 1.0f }, flTime );
}

void GamepadUIGenericConfirmationPanel::Paint()
{
    BaseClass::Paint();

    PaintText();
    // Workaround focus shifting to main menu and getting the wrong gradients
    // causing us to not over paint everything leading to weird left over bits of text
    UpdateGradients();
}

void GamepadUIGenericConfirmationPanel::OnCommand( const char* pCommand )
{
    if ( !V_strcmp( pCommand, "action_cancel" ) )
    {
        Close();
    }
    else if ( !V_strcmp( pCommand, "action_apply" ) )
    {
        if ( m_pExtra )
            m_pExtra();
        Close();
    }
    else if ( !V_strcmp( pCommand, "action_okay" ) )
    {
        m_pCommand();
        Close();
    }
}

CON_COMMAND( gamepadui_openquitgamedialog, "" )
{
    new GamepadUIGenericConfirmationPanel( GamepadUI::GetInstance().GetBasePanel(), "QuitConfirmationPanel", "#GameUI_QuitConfirmationTitle", "#GameUI_QuitConfirmationText",
    []()
    {
        GamepadUI::GetInstance().GetEngineClient()->ClientCmd_Unrestricted( "quit" );
    } );
}

// In a single player level: "Return to main menu" asks whether to save first (like the quit dialog does).
static void GamepadUI_SaveToNewSlot()
{
    ConVarRef merged_savedir( "merged_savedir", true );
    const char *pDir = merged_savedir.IsValid() ? merged_savedir.GetString() : "save/";
    char szFileName[ _MAX_PATH ];
    for ( int i = 0; i < 1000; i++ )
    {
        V_snprintf( szFileName, sizeof( szFileName ), "%shalf-life-%03i.sav", pDir, i );
        FileHandle_t fp = g_pFullFileSystem->Open( szFileName, "rb" );
        if ( !fp )
        {
            char szCmd[ 128 ];
            V_snprintf( szCmd, sizeof( szCmd ), "save half-life-%03i\n", i );
            GamepadUI::GetInstance().GetEngineClient()->ClientCmd_Unrestricted( szCmd );
            return;
        }
        g_pFullFileSystem->Close( fp );
    }
}

CON_COMMAND( gamepadui_openreturnmenudialog, "" )
{
    IVEngineClient *pEngine = GamepadUI::GetInstance().GetEngineClient();
    if ( pEngine->GetMaxClients() != 1 )
    {
        pEngine->ClientCmd_Unrestricted( "disconnect;startupmenu" );
        return;
    }

    GamepadUIGenericConfirmationPanel *pPanel = new GamepadUIGenericConfirmationPanel( GamepadUI::GetInstance().GetBasePanel(), "ReturnMenuPanel",
        "#Merged_MainMenu", "#Merged_ReturnText",
    []()
    {
        GamepadUI_SaveToNewSlot();
        GamepadUI::GetInstance().GetEngineClient()->ClientCmd_Unrestricted( "disconnect;startupmenu" );
    } );
    pPanel->SetExtraAction( "#Merged_ReturnSave", "#Merged_ReturnNoSave", []()
    {
        GamepadUI::GetInstance().GetEngineClient()->ClientCmd_Unrestricted( "disconnect;startupmenu" );
    } );
}
