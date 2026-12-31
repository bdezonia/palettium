/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include "../windows/win31/pal_grab_text.h"
#include "../windows/win31/pal_grab_sample.h"
static PAL_VddTextFrame frame;
int main(void)
{
    sample(&frame);
    return fwrite(&frame,1,sizeof(frame),stdout)!=sizeof(frame) || fflush(stdout)!=0;
}
