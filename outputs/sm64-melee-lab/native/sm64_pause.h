#ifndef SMB_PAUSE_H
#define SMB_PAUSE_H
enum { SMB_PAUSE_MELEE=1, SMB_PAUSE_WORLD, SMB_PAUSE_RESUME, SMB_PAUSE_QUIT };
int smb_host_pause_begin(void);
void smb_host_pause_end(void);
int smb_host_pause_input(void);
void smb_host_pause_capture(const float*,const float*);
int smb_host_pause_view(float*,float*);
void smb_host_pause_previous(float*,float*);
int smb_host_pause_overlay(void);
#endif
